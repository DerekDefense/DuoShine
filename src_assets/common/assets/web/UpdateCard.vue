<script setup>
// duoshine: which version this is, whether there is a newer one, and the choices about it. All of it comes from
// /api/duoshine/update. This page itself asks nothing of the internet.
import { computed, onMounted, onUnmounted, ref } from 'vue'
import { Download, RefreshCw } from 'lucide-vue-next'

const props = defineProps({ version: String })
const state = ref(null)
const refused = ref('')
const away = ref(false)
const asks = ref(false)
let clock

const offer = computed(() => state.value?.available)
const installing = computed(() => state.value?.installing)
const notes = computed(() => (offer.value?.notes ?? '').replace(/^[-*] /gm, '• ').replace(/^#+ |[*`]/gm, '').replace(/\[([^\]]*)\]\([^)]*\)/g, '$1')) // as text only
const checked = computed(() => state.value?.checked ? new Date(state.value.checked * 1000).toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' }) : '')
const title = computed(() => {
  if (installing.value) return `Installing DuoShine ${installing.value.version}…`
  if (offer.value) return `DuoShine ${offer.value.version} is available`
  return `DuoShine ${state.value?.version ?? props.version}`
})

function take(answer) {
  if (away.value && state.value && answer.version !== state.value.version) location.reload() // the new version brings its own page
  state.value = answer
  refused.value = answer.refused ?? ''
  away.value = false
}

async function ask(wish) {
  try {
    take(await fetch('./api/duoshine/update', wish ? {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(wish)
    } : {}).then((r) => {
      if (!r.ok) throw r.status
      return r.json()
    }))
  } catch (e) {
    // While it installs, DuoShine is away for a moment. On SteamOS it comes back with a new password, so this page can't follow it.
    if (e === 401 && installing.value) location.reload()
    away.value = true
  }
  clearTimeout(clock)
  clock = setTimeout(ask, state.value?.checking || installing.value ? 1000 : 30000)
}

function install() {
  asks.value = false
  ask({ install: offer.value.version })
}

onMounted(() => ask())
onUnmounted(() => clearTimeout(clock))
</script>

<template>
  <div class="card my-4" id="updates">
    <div class="card-body">
      <h2>{{ title }}</h2>
      <template v-if="state">
        <div v-if="installing" class="my-3">
          <div class="progress" role="progressbar" :aria-valuenow="installing.percent" aria-valuemin="0" aria-valuemax="100" aria-label="Installing">
            <div class="progress-bar progress-bar-striped progress-bar-animated" :style="{ width: Math.max(installing.percent, 8) + '%' }"></div>
          </div>
          <p class="mt-2 mb-0">DuoShine restarts by itself. This takes about a minute.</p>
        </div>
        <template v-else-if="offer">
          <p>You have {{ state.version }}.<span v-if="offer.prerelease"> The new one is a prerelease.</span><span v-if="offer.skipped"> You chose to skip this version.</span></p>
          <p v-if="offer.notes" style="white-space: pre-line">{{ notes }}</p>
          <p><a :href="offer.page" target="_blank" rel="noopener">What’s new</a></p>
          <div v-if="asks" class="alert alert-info">
            <p>Install DuoShine {{ offer.version }} now? DuoShine restarts. Your settings and paired devices stay.</p>
            <button class="btn btn-primary me-2" @click="install">Install</button>
            <button class="btn btn-secondary" @click="asks = false">Not Now</button>
          </div>
          <div v-else>
            <button v-if="state.canInstall" class="btn btn-primary me-2 mb-2" :disabled="state.streaming" @click="asks = true">
              <download :size="18" class="icon"></download>
              Update
            </button>
            <button v-if="!offer.skipped" class="btn btn-secondary me-2 mb-2" @click="ask({ skip: offer.version })">Skip This Version</button>
          </div>
          <p v-if="state.streaming" class="form-text">A device is streaming. You can update when it has stopped.</p>
        </template>
        <p v-else-if="state.checked && !state.trouble">This is the newest version. Last checked: {{ checked }}</p>
        <div v-if="state.failed" class="alert alert-danger mt-3">The update didn’t work. {{ state.failed }}</div>
        <div v-if="refused" class="alert alert-warning">{{ refused }}</div>
        <div v-if="state.trouble" class="alert alert-warning">{{ state.trouble }}</div>
        <template v-if="!installing">
          <button class="btn btn-secondary mb-3" :disabled="state.checking" @click="ask({ check: true })">
            <refresh-cw :size="18" class="icon"></refresh-cw>
            {{ state.checking ? 'Checking…' : 'Check for Updates' }}
          </button>
          <div class="form-check">
            <input class="form-check-input" type="checkbox" id="updates-automatic" :checked="state.automatic" @change="ask({ automatic: $event.target.checked })">
            <label class="form-check-label" for="updates-automatic">Look for a new version once a day</label>
            <div class="form-text">DuoShine asks GitHub and tells you. It never installs one by itself.</div>
          </div>
          <div class="form-check mt-2">
            <input class="form-check-input" type="checkbox" id="updates-prereleases" :checked="state.prereleases" @change="ask({ prereleases: $event.target.checked })">
            <label class="form-check-label" for="updates-prereleases">Include prereleases</label>
            <div class="form-text">Early versions, for trying out. They may have more faults.</div>
          </div>
        </template>
      </template>
    </div>
  </div>
</template>
