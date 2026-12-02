<template>
    <div class="card">
        <div class="card-body">
            <h2>{{ $t('resource_card.resources') }}</h2>
            <p>{{ $t('resource_card.resources_desc') }}</p>
            <div class="d-flex flex-wrap gap-2 mt-4">
                <a class="btn btn-secondary" href="https://github.com/ClassicOldSong/Apollo/discussions" target="_blank">
                  <SimpleIcon icon="GitHub" :size="18" class="icon"></SimpleIcon>
                  {{ $t('resource_card.github_discussions') }}
                </a>
                <a class="btn btn-info" href="https://github.com/ClassicOldSong/Apollo/wiki" target="_blank">
                  <BookOpen :size="18" class="icon"></BookOpen>
                  {{ $t('resource_card.github_wiki') }}
                </a>
                <a class="btn btn-info" href="https://github.com/ClassicOldSong/Apollo/wiki/Stuttering-Clinic" target="_blank">
                  <BookOpen :size="18" class="icon"></BookOpen>
                  {{ $t('resource_card.github_stuttering_clinic') }}
                </a>
            </div>
        </div>
    </div>
    <!-- Support -->
    <div class="card mt-4">
        <div class="card-body">
            <h2>{{ $t('resource_card.support_title') }}</h2>
            <p>{{ $t('resource_card.support_desc') }}</p>
            <div class="d-flex flex-wrap gap-2 mt-4">
                <a class="btn btn-warning" href="https://buymeacoffee.com/leonidas10009" target="_blank" rel="noopener">
                  <Coffee :size="18" class="icon"></Coffee>
                  {{ $t('resource_card.support_button') }}
                </a>
            </div>
        </div>
    </div>
    <!-- Legal -->
    <div class="card mt-4">
        <div class="card-body">
            <h2>{{ $t('resource_card.legal') }}</h2>
            <p>{{ $t('resource_card.legal_desc') }}</p>
            <div class="d-flex flex-wrap gap-2 mt-4">
                <a class="btn btn-danger" href="https://github.com/leonidas10009/Apollo_2026/blob/main/LICENSE"
                    target="_blank">
                  <FileText :size="18" class="icon"></FileText>
                  {{ $t('resource_card.license') }}
                </a>
                <a class="btn btn-danger" href="https://github.com/leonidas10009/Apollo_2026/blob/main/NOTICE"
                    target="_blank">
                  <AlertCircle :size="18" class="icon"></AlertCircle>
                  {{ $t('resource_card.third_party_notice') }}
                </a>
            </div>
        </div>
    </div>
</template>

<script>
import {
  AlertCircle,
  BookOpen,
  Coffee,
  FileText,
} from '@lucide/vue'
import SimpleIcon from './SimpleIcon.vue'

export default {
  components: {
    SimpleIcon,
    AlertCircle,
    BookOpen,
    Coffee,
    FileText,
  },
}
</script>
