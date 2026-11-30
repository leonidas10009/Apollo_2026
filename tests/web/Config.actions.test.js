import { beforeEach, describe, expect, it, vi } from 'vitest'

vi.mock('../../src_assets/common/assets/web/fetch_utils', () => ({
  apiFetch: vi.fn(() => Promise.resolve({ status: 200 })),
}))

import { apiFetch } from '../../src_assets/common/assets/web/fetch_utils'
import Config from '../../src_assets/common/assets/web/Config.vue'

beforeEach(() => vi.clearAllMocks())

describe('configuration actions', () => {
  it('keeps an explicit empty server command list in the saved payload', async () => {
    const context = {
      saved: false,
      restarted: false,
      serialize: () => ({ server_cmd: [], sunshine_name: 'apollo' }),
      tabs: [
        {
          options: {
            server_cmd: [],
            sunshine_name: 'apollo',
          },
        },
      ],
    }

    await Config.methods.save.call(context)

    const [, options] = apiFetch.mock.calls[0]
    expect(JSON.parse(options.body)).toEqual({ server_cmd: [] })
  })
})
