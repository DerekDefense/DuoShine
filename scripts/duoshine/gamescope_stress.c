// Opens and closes a capture of Gamescope again and again, asking for another size each time: what a fold does, many times over.
//   gamescope_stress NODE_SERIAL ROUNDS PAUSE_MS   (pausing before letting go, as DuoShine does, or 0 for not)
//   cc gamescope_stress.c -o gamescope_stress $(pkg-config --cflags --libs libpipewire-0.3)
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
static struct pw_thread_loop *loop; static struct pw_stream *stream; static volatile int frames, state;
static void process(void *d) { struct pw_buffer *b = pw_stream_dequeue_buffer(stream); if (b) { frames++; pw_stream_queue_buffer(stream, b); } }
static void changed(void *d, enum pw_stream_state o, enum pw_stream_state n, const char *e) { state = n; if (e) printf("error %s\n", e); }
static void param(void *d, uint32_t id, const struct spa_pod *p) {
  if (!p || id != SPA_PARAM_Format) return;
  uint8_t buf[1024]; struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof buf); const struct spa_pod *ps[1];
  ps[0] = spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(1 << SPA_DATA_MemFd));
  pw_stream_update_params(stream, ps, 1);
}
static const struct pw_stream_events ev = { PW_VERSION_STREAM_EVENTS, .process = process, .state_changed = changed, .param_changed = param };
int main(int c, char **v) {
  int rounds = atoi(v[2]), pause = atoi(v[3]), hang = c > 4 ? atoi(v[4]) : 0, dead = 0; pw_init(0, 0);
  loop = pw_thread_loop_new("s", 0); struct pw_context *cx = pw_context_new(pw_thread_loop_get_loop(loop), 0, 0); pw_thread_loop_start(loop);
  pw_thread_loop_lock(loop); struct pw_core *core = pw_context_connect(cx, 0, 0); pw_thread_loop_unlock(loop);
  if (!core) { printf("no pipewire\n"); return 1; }
  for (int i = 0; i < rounds; i++) {
    frames = 0; struct spa_hook h = {0}; uint8_t buf[1024]; struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof buf); const struct spa_pod *p[1];
    int w = i % 2 ? 1280 : 1672, hh = i % 2 ? 720 : 940;
    p[0] = spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
      SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_BGRx), SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&SPA_RECTANGLE(w, hh), &SPA_RECTANGLE(1, 1), &SPA_RECTANGLE(8192, 8192)), 0x70000 /* Gamescope: requested size */, SPA_POD_Rectangle(&SPA_RECTANGLE(w, hh)));
    pw_thread_loop_lock(loop);
    stream = pw_stream_new(core, "stress", pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_TARGET_OBJECT, v[1], NULL));
    pw_stream_add_listener(stream, &h, &ev, 0);
    pw_stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY, PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS, p, 1);
    pw_thread_loop_unlock(loop);
    for (int t = 0; t < 1000 && frames < 6; t++) usleep(1000);
    if (frames < 6 && ++dead > 5) { printf("no more pictures after round %d\n", i - 5); return 2; }
    if (frames >= 6) dead = 0;
    usleep(rand() % 17000);
    if (pause) { pw_thread_loop_lock(loop); pw_stream_set_active(stream, false); pw_thread_loop_unlock(loop); usleep(pause * 1000); }
    if (hang) { pw_thread_loop_stop(loop); usleep(hang * 1000); pw_stream_disconnect(stream); pw_stream_destroy(stream); pw_thread_loop_start(loop); }
    else { pw_thread_loop_lock(loop); pw_stream_destroy(stream); pw_thread_loop_unlock(loop); }
  }
  printf("%d rounds\n", rounds); return 0;
}
