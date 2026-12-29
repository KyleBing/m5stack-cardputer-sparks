import DefaultTheme from 'vitepress/theme'
import Ext14Wiring from './Ext14Wiring.vue'
import VersionSwitcher from './VersionSwitcher.vue'
import './custom.css'
import type { EnhanceAppContext } from 'vitepress'

export default {
  extends: DefaultTheme,
  enhanceApp({ app }: EnhanceAppContext) {
    app.component('VersionSwitcher', VersionSwitcher)
    app.component('Ext14Wiring', Ext14Wiring)
  },
}
