<script lang="ts">
import { ref } from 'vue'

// 所有 14P 接线图共用同一个朝向，切一处全部跟着切
const backUp = ref(false)
</script>

<script setup lang="ts">
import { computed } from 'vue'
import { useData, withBase } from 'vitepress'

const props = defineProps<{
  /** docs/public/diagrams 下的文件名前缀，实际文件为 <name>-front|back[-en].svg */
  name: string
  height: string
  alt: string
}>()

const { lang } = useData()
const zh = computed(() => lang.value.startsWith('zh'))

const t = computed(() =>
  zh.value
    ? {
        label: '14P 朝向',
        front: '正面朝上',
        back: '背面朝上',
        frontTip: '屏幕朝上：上排是奇数针 #1–#13，左端靠近电源开关。',
        backTip: '后盖朝上：上排是偶数针 #14–#2，左端靠近 microSD，顺序与后盖标签一致。',
      }
    : {
        label: '14P orientation',
        front: 'Front up',
        back: 'Back up',
        frontTip: 'Screen up: odd pins #1–#13 on top, power switch on the left.',
        backTip: 'Back cover up: even pins #14–#2 on top, microSD on the left, matching the label on the back.',
      },
)

const src = (side: 'front' | 'back') =>
  withBase(`/diagrams/${props.name}-${side}${zh.value ? '' : '-en'}.svg`)
</script>

<template>
  <div class="ext14-wiring">
    <div class="ext14-bar">
      <span class="ext14-label">{{ t.label }}</span>
      <div class="ext14-control">
        <button type="button" class="ext14-side" :class="{ on: !backUp }" tabindex="-1" @click="backUp = false">
          {{ t.front }}
        </button>
        <button
          type="button"
          class="ext14-switch"
          role="switch"
          :aria-checked="backUp"
          :aria-label="`${t.label}: ${t.back}`"
          @click="backUp = !backUp"
        >
          <span class="ext14-knob" />
        </button>
        <button type="button" class="ext14-side" :class="{ on: backUp }" tabindex="-1" @click="backUp = true">
          {{ t.back }}
        </button>
      </div>
    </div>
    <!-- 两条说明叠在同一格，切换时高度不变 -->
    <div class="ext14-tip">
      <span :class="{ off: backUp }" :aria-hidden="backUp">{{ t.frontTip }}</span>
      <span :class="{ off: !backUp }" :aria-hidden="!backUp">{{ t.backTip }}</span>
    </div>
    <img v-show="!backUp" :src="src('front')" width="800" :height="height" :alt="`${alt} (${t.front})`">
    <img v-show="backUp" :src="src('back')" width="800" :height="height" :alt="`${alt} (${t.back})`">
  </div>
</template>

<style scoped>
.ext14-bar {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 6px 12px;
  font-size: 14px;
  line-height: 20px;
}

.ext14-label {
  font-weight: 600;
  color: var(--vp-c-text-1);
}

.ext14-control {
  display: flex;
  align-items: center;
  gap: 8px;
}

.ext14-side {
  font-weight: 500;
  color: var(--vp-c-text-2);
  transition: color 0.2s;
}

.ext14-side.on {
  color: var(--vp-c-brand-1);
}

.ext14-switch {
  position: relative;
  flex: none;
  width: 44px;
  height: 24px;
  border: 1px solid var(--vp-c-divider);
  border-radius: 12px;
  background: var(--vp-switch-bg, var(--vp-c-bg-soft));
}

.ext14-switch:hover {
  border-color: var(--vp-c-brand-1);
}

.ext14-switch:focus-visible {
  outline: 2px solid var(--vp-c-brand-1);
  outline-offset: 2px;
}

.ext14-knob {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: var(--vp-c-brand-1);
  transition: transform 0.2s;
}

.ext14-switch[aria-checked='true'] .ext14-knob {
  transform: translateX(20px);
}

.ext14-tip {
  display: grid;
  margin: 6px 0 8px;
  font-size: 13px;
  line-height: 1.45;
  color: var(--vp-c-text-2);
}

.ext14-tip span {
  grid-area: 1 / 1;
}

.ext14-tip .off {
  visibility: hidden;
}
</style>
