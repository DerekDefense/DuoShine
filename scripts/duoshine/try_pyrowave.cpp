// A 10-bit PyroWave encoder that began with a picture from memory has to encode a shared one as it would without.
// The same steps as in src/pyrowave_encode.cpp, with the library's own decoder to see what came out. Run it with try_pyrowave.sh.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <vector>
#include <vulkan/vulkan.h>
#include "third-party/pyrowave/pyrowave.h"

#define USE(x) static decltype(&::x) x##_;
#define EACH(F) F(pyrowave_create_default_device) F(pyrowave_device_set_queue_type) F(pyrowave_device_report_performance_stats) F(pyrowave_device_get_vk_device_handles) F(pyrowave_encoder_create) F(pyrowave_encoder_destroy) \
  F(pyrowave_encoder_encode_cpu) F(pyrowave_encoder_set_ycbcr_scaling_factor) F(pyrowave_encoder_encode_gpu_scaled) F(pyrowave_encoder_packetize) \
  F(pyrowave_decoder_create) F(pyrowave_decoder_destroy) F(pyrowave_decoder_push_packet) F(pyrowave_decoder_decode_cpu_buffer_synchronous)
EACH(USE)

#define MUST(x) do { if (auto r = (x); (int) r != 0) { printf("failed (%d): %s\n", (int) r, #x); exit(1); } } while (0)

constexpr int W = 640, H = 480;

static uint32_t memory_type(VkPhysicalDevice gpu, uint32_t allowed, VkMemoryPropertyFlags wanted) {
  VkPhysicalDeviceMemoryProperties all;
  vkGetPhysicalDeviceMemoryProperties(gpu, &all);
  for (uint32_t i = 0; i < all.memoryTypeCount; i++) {
    if ((allowed & 1u << i) && (all.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
  }
  printf("no memory\n");
  exit(1);
}

int main() {
  auto library = dlopen("libpyrowave-shared.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!library) return puts(dlerror()), 1;
#define LOAD(x) if (!(x##_ = (decltype(x##_)) dlsym(library, #x))) return puts("missing " #x), 1;
  EACH(LOAD)
  pyrowave_device device;
  MUST(pyrowave_create_default_device_(&device));
  pyrowave_device_set_queue_type_(device, VK_QUEUE_COMPUTE_BIT);
  VkInstance instance;
  VkPhysicalDevice gpu;
  VkDevice vk;
  pyrowave_device_get_vk_device_handles_(device, &instance, &gpu, &vk);

  // Flat areas and shapes, in ten bits of red, green and blue.
  std::vector<uint32_t> picture(W * H);
  std::vector<double> light(W * H);  // what its luma has to be, as a 10-bit code
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      uint32_t r = 200, g = 300, b = 400;
      if (x > 80 && x < 300 && y > 60 && y < 260) r = 900, g = 850, b = 100;
      if ((x - 450) * (x - 450) + (y - 300) * (y - 300) < 10000) r = 60, g = 700, b = 650;
      if (y > 400) r = g = b = x * 1023 / W;
      picture[y * W + x] = r | g << 10 | b << 20 | 3u << 30;
      light[y * W + x] = 64 + 876 * (0.2126 * r + 0.7152 * g + 0.0722 * b) / 1023;
    }
  }

  // The same as an image of the graphics card, standing in for the one the screen capture shares.
  VkBufferCreateInfo buffer_info {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  buffer_info.size = picture.size() * 4;
  buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VkBuffer buffer;
  MUST(vkCreateBuffer(vk, &buffer_info, nullptr, &buffer));
  VkMemoryRequirements needs;
  vkGetBufferMemoryRequirements(vk, buffer, &needs);
  VkMemoryAllocateInfo allocate {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, needs.size, memory_type(gpu, needs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
  VkDeviceMemory staging;
  MUST(vkAllocateMemory(vk, &allocate, nullptr, &staging));
  MUST(vkBindBufferMemory(vk, buffer, staging, 0));
  void *mapped;
  MUST(vkMapMemory(vk, staging, 0, VK_WHOLE_SIZE, 0, &mapped));
  std::memcpy(mapped, picture.data(), buffer_info.size);

  VkImageCreateInfo image_info {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  image_info.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
  image_info.imageType = VK_IMAGE_TYPE_2D;
  image_info.format = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  image_info.extent = {W, H, 1};
  image_info.mipLevels = image_info.arrayLayers = 1;
  image_info.samples = VK_SAMPLE_COUNT_1_BIT;
  image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VkImage image;
  MUST(vkCreateImage(vk, &image_info, nullptr, &image));
  vkGetImageMemoryRequirements(vk, image, &needs);
  allocate = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, needs.size, memory_type(gpu, needs.memoryTypeBits, 0)};
  VkDeviceMemory memory;
  MUST(vkAllocateMemory(vk, &allocate, nullptr, &memory));
  MUST(vkBindImageMemory(vk, image, memory, 0));

  VkQueue queue;
  vkGetDeviceQueue(vk, 0, 0, &queue);
  VkCommandPoolCreateInfo pool_info {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  VkCommandPool pool;
  MUST(vkCreateCommandPool(vk, &pool_info, nullptr, &pool));
  VkCommandBufferAllocateInfo command_info {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
  VkCommandBuffer command;
  MUST(vkAllocateCommandBuffers(vk, &command_info, &command));
  VkCommandBufferBeginInfo begin {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  MUST(vkBeginCommandBuffer(command, &begin));
  VkImageMemoryBarrier barrier {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
  VkBufferImageCopy copy {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {W, H, 1}};
  vkCmdCopyBufferToImage(command, buffer, image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
  MUST(vkEndCommandBuffer(command));
  VkSubmitInfo submit {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &command;
  MUST(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
  MUST(vkQueueWaitIdle(queue));

  const pyrowave_rate_control rate {400 * 1024};
  auto run = [&](const char *name, bool blank_first, bool fix) {
    pyrowave_encoder encoder;
    pyrowave_encoder_create_info create {device, W, H, PYROWAVE_CHROMA_SUBSAMPLING_444};
    MUST(pyrowave_encoder_create_(&create, &encoder));
    if (blank_first) {
      std::vector<uint16_t> black(W * H, 64), middle(W * H, 512);
      pyrowave_cpu_buffer blank {{black.data(), middle.data(), middle.data()}, {W * 2, W * 2, W * 2}, {W * H * 2, W * H * 2, W * H * 2}, W, H, PYROWAVE_CPU_BUFFER_FORMAT_YUV444P10};
      MUST(pyrowave_encoder_encode_cpu_(encoder, &blank, &rate));
    }
    pyrowave_scaled_encode_info shared {};
    shared.view = {image, W, H, image_info.format, image_info.format, 0, 0, VK_IMAGE_ASPECT_COLOR_BIT, VK_COMPONENT_SWIZZLE_IDENTITY, VK_IMAGE_LAYOUT_GENERAL};
    shared.input_color_space = shared.output_color_space = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    shared.intermediate_plane_format = VK_FORMAT_R16_UNORM;
    shared.ycbcr_chroma_midpoint = 512.f / 1023.f;
    shared.ycbcr_range = VK_SAMPLER_YCBCR_RANGE_ITU_NARROW;
    shared.ycbcr_range_bit_depth = 10;
    for (int i = 0; i < 30; i++) {  // several, as in a stream: the last one is looked at
      if (fix) pyrowave_encoder_set_ycbcr_scaling_factor_(encoder, 1.0f);
      MUST(pyrowave_encoder_encode_gpu_scaled_(encoder, nullptr, nullptr, &shared, &rate));
    }
    std::vector<uint8_t> frame(rate.maximum_bitstream_size * 4);
    pyrowave_packet packet {};
    size_t count = 0;
    MUST(pyrowave_encoder_packetize_(encoder, &packet, frame.size(), &count, frame.data(), frame.size()));

    pyrowave_decoder decoder;
    pyrowave_decoder_create_info decode {device, W, H, PYROWAVE_CHROMA_SUBSAMPLING_444, false};
    MUST(pyrowave_decoder_create_(&decode, &decoder));
    MUST(pyrowave_decoder_push_packet_(decoder, frame.data() + packet.offset, packet.size));
    std::vector<uint16_t> y(W * H), cb(W * H), cr(W * H);
    pyrowave_cpu_buffer out {{y.data(), cb.data(), cr.data()}, {W * 2, W * 2, W * 2}, {W * H * 2, W * H * 2, W * H * 2}, W, H, PYROWAVE_CPU_BUFFER_FORMAT_YUV444P16};
    MUST(pyrowave_decoder_decode_cpu_buffer_synchronous_(decoder, &out));
    double squares = 0;
    for (int i = 0; i < W * H; i++) {
      const double wrong = y[i] * 1023.0 / 65535 - light[i];
      squares += wrong * wrong;
    }
    const double psnr = 10 * std::log10(1023.0 * 1023.0 / std::max(squares / (W * H), 1e-9));
    printf("%-28s luma %5.1f dB, frame %zu KB\n", name, psnr, packet.size / 1024);
    pyrowave_decoder_destroy_(decoder);
    pyrowave_encoder_destroy_(encoder);
    return psnr;
  };
  const double alone = run("no blank frame first:", false, false);
  run("blank frame first:", true, false);
  const double mended = run("blank frame first, mended:", true, true);
  // What DuoShine writes to its log now and then
  int steps = 0;
  pyrowave_device_report_performance_stats_(device, [](void *count, const char *line) {
    if (strstr(line, "ms per frame")) ++*static_cast<int *>(count);
    puts(line);
  }, &steps, true);
  return alone > 40 && mended > 40 && steps > 0 ? 0 : 1;
}
