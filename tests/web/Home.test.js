import { mount, flushPromises } from '@vue/test-utils'
import { afterEach, describe, expect, it, vi } from 'vitest'

vi.mock('../../src_assets/common/assets/web/ResourceCard.vue', () => ({
  default: { template: '<div />' },
}))

import Home from '../../src_assets/common/assets/web/Home.vue'

async function mountHome(platform, { developmentVersion = true, licensed = true, serviceAvailable = true, gamepadDriver = 'virtualhid', permissions = [], apps = [], currentApp = '', clients = [], updateStatus = null } = {}) {
  vi.stubGlobal('fetch', vi.fn(async url => {
    if (url === './api/config') {
      return { json: async () => ({ platform, controller: 'enabled', gamepad_driver: gamepadDriver, version: '2026.927.1200' }) }
    }
    if (url === './api/apps') {
      return { json: async () => ({ apps, current_app: currentApp, host_name: 'Test Host' }) }
    }
    if (url === './api/clients/list') {
      return { json: async () => ({ named_certs: clients, platform, status: true }) }
    }
    if (url === './api/virtual-input/status') {
      return {
        json: async () => ({
          virtualhid: { installed: true, development_version: developmentVersion, version_compatible: true },
          vigembus: { installed: false, version_compatible: false },
        }),
      }
    }
    if (url === './api/permissions') {
      return { json: async () => ({ permissions }) }
    }
    if (url === './api/virtual-input/license') {
      return { json: async () => ({ licensed, service_available: serviceAvailable }) }
    }
    if (url === './api/logs') {
      return { text: async () => '' }
    }
    if (url === './api/updates') {
      return {
        ok: true,
        json: async () => updateStatus || ({
          status: true,
          current_version: '2026.927.1200',
          current_dirty: false,
          platform,
          notify_pre_releases: false,
          checking: false,
          applying: false,
          apply_supported: platform === 'windows',
          can_apply: false,
          update_available: false,
          update: null,
          stable: {
            version: '2026.927.1200',
            tag_name: 'v2026.927.1200',
            name: 'Apollo 2026.927.1200',
            body: 'Release notes',
            html_url: 'https://example.test/release',
          },
          prerelease: null,
          last_result: null,
        }),
      }
    }
    if (url === 'https://api.github.com/repos/leonidas10009/Apollo_2026/releases/latest') {
      return { json: async () => ({ tag_name: 'v2026.927.1200' }) }
    }
    if (url === 'https://api.github.com/repos/leonidas10009/Apollo_2026/releases') {
      return { json: async () => [{ tag_name: 'v2026.927.1200', prerelease: true }] }
    }
    throw new Error(`Unexpected fetch: ${url}`)
  }))

  const wrapper = mount(Home, {
    global: {
      mocks: { $t: key => key },
      stubs: { RouterLink: true },
    },
  })
  await flushPromises()
  return wrapper
}

afterEach(() => {
  vi.unstubAllGlobals()
})

describe('development broker home notice', () => {
  it('links to permission controls when macOS is missing required access', async () => {
    const wrapper = await mountHome('macos', { permissions: [
      { id: 'screen_recording', status: 'denied', required: true, verifiable: true },
      { id: 'notifications', status: 'denied', required: false, verifiable: true },
      { id: 'local_network', status: 'on_use', required: true, verifiable: false },
    ] })
    expect(wrapper.text()).toContain('index.permissions_missing_title')
    expect(wrapper.findAll('.alert-warning a, .alert-warning router-link-stub').length).toBeGreaterThan(0)
    wrapper.unmount()
  })

  it('links to permission guidance when Windows cannot access its config directory', async () => {
    const wrapper = await mountHome('windows', { permissions: [
      { id: 'config_directory', status: 'denied', required: true, verifiable: true },
    ] })
    expect(wrapper.text()).toContain('index.permissions_missing_title')
    wrapper.unmount()
  })

  it.each(['windows', 'macos'])('shows the development card on %s', async platform => {
    const wrapper = await mountHome(platform)

    expect(fetch).toHaveBeenCalledWith('./api/virtual-input/status')
    expect(wrapper.get('.alert.my-4').text()).toContain('index.virtualhid_development_title')
    expect(wrapper.get('.alert.my-4').text()).toContain('index.virtualhid_development_desc')
    wrapper.unmount()
  })

  it('prioritizes a macOS license warning over the development card', async () => {
    const wrapper = await mountHome('macos', { licensed: false })

    expect(wrapper.get('.alert.my-4').text()).toContain('index.virtualhid_macos_license_title')
    expect(wrapper.get('.alert.my-4').text()).not.toContain('index.virtualhid_development_title')
    wrapper.unmount()
  })

  it('shows the macOS broker warning when the license service is unavailable', async () => {
    const wrapper = await mountHome('macos', { licensed: false, serviceAvailable: false })

    expect(wrapper.get('.alert.my-4').text()).toContain('index.virtualhid_broker_unavailable_title')
    expect(wrapper.get('.alert.my-4').text()).not.toContain('index.virtualhid_development_title')
    wrapper.unmount()
  })

  it('does not show a development card for a stable macOS broker', async () => {
    const wrapper = await mountHome('macos', { developmentVersion: false })

    expect(wrapper.find('.alert.my-4').exists()).toBe(false)
    wrapper.unmount()
  })

  it('does not show a broker card when gamepads are disabled', async () => {
    const wrapper = await mountHome('macos', { gamepadDriver: 'none' })

    expect(wrapper.find('.alert.my-4').exists()).toBe(false)
    wrapper.unmount()
  })

  it('sanitizes release notes before rendering them with v-html', async () => {
    const wrapper = await mountHome('windows')

    const html = wrapper.vm.convertMarkdownToHtml(
      '<p>safe</p><img src="x" onerror="alert(1)"><script>alert(2)</script>'
    )

    expect(html).toContain('safe')
    expect(html).not.toContain('onerror')
    expect(html).not.toContain('<script')
    wrapper.unmount()
  })

  it('summarizes paired devices, applications and the running app', async () => {
    const wrapper = await mountHome('windows', {
      apps: [
        { uuid: 'app-steam', name: 'Steam' },
        { uuid: 'app-desktop', name: 'Desktop' },
      ],
      currentApp: 'app-steam',
      clients: [
        { uuid: 'client-deck', name: 'Steam Deck', connected: true },
        { uuid: 'client-tv', name: 'Living Room TV', connected: false },
      ],
    })

    const statValues = wrapper.findAll('.stat-card-value').map(node => node.text())
    expect(statValues[0]).toBe('2')
    expect(statValues[1]).toBe('2')
    expect(wrapper.get('.dashboard-hero-title').text()).toBe('Steam')
    expect(wrapper.text()).toContain('Test Host')
    expect(wrapper.text()).toContain('Steam Deck')
    expect(wrapper.text()).toContain('Living Room TV')
    wrapper.unmount()
  })

  it('offers the assisted update when a newer release is available', async () => {
    const release = {
      version: '2026.928.1200',
      tag_name: 'v2026.928.1200',
      name: 'Apollo 2026.928.1200',
      body: 'Release notes',
      html_url: 'https://example.test/release',
    }
    const wrapper = await mountHome('windows', {
      updateStatus: {
        status: true,
        current_version: '2026.927.1200',
        current_dirty: false,
        platform: 'windows',
        notify_pre_releases: false,
        checking: false,
        applying: false,
        apply_supported: true,
        can_apply: true,
        update_available: true,
        update: release,
        stable: release,
        prerelease: null,
        last_result: null,
      },
    })

    expect(wrapper.text()).toContain('index.update_now')
    wrapper.unmount()
  })

  it('shows a failed update message only once', async () => {
    const message = 'The downloaded update failed SHA-256 verification'
    const release = {
      version: '2026.928.1200',
      tag_name: 'v2026.928.1200',
      name: 'Apollo 2026.928.1200',
      body: 'Release notes',
      html_url: 'https://example.test/release',
    }
    const wrapper = await mountHome('windows', {
      updateStatus: {
        status: true,
        current_version: '2026.927.1200',
        current_dirty: false,
        platform: 'windows',
        notify_pre_releases: false,
        checking: false,
        applying: false,
        apply_supported: true,
        can_apply: true,
        update_available: true,
        update: release,
        stable: release,
        prerelease: null,
        error: message,
        last_result: { state: 'failed', message },
      },
    })

    const alerts = wrapper.findAll('.alert').filter(node => {
      const text = node.text()
      return text.includes(message) || text.includes('index.update_failed')
    })
    expect(alerts).toHaveLength(1)
    wrapper.unmount()
  })
})
