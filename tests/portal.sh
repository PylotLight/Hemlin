#!/usr/bin/env bash
# Portal contract: the served file must keep its screens, its API calls and
# the fishkit design tokens it ports (docs/ui-plan.md).
set -euo pipefail
cd "$(dirname "$0")/.."
html=web/index.html
fail=0
want() { # want <description> <grep-pattern>
  if grep -qF -- "$2" "$html"; then
    printf 'ok   %s\n' "$1"
  else
    printf 'FAIL %s (missing: %s)\n' "$1" "$2"
    fail=1
  fi
}

want "Hemlin page title"             '<title>Hemlin — Blood NAS</title>'
want "Hemlin portal heading"         '<h1><b>Hemlin</b> · Blood NAS</h1>'
want "overview screen"             'id="s-overview"'
want "inventory screen"            'id="s-inventory"'
want "disks screen"                'id="s-disks"'
want "shares screen"               'id="s-shares"'
want "users screen"                'id="s-users"'
want "jobs screen"                 'id="s-jobs"'

want "health route"                '"/api/health"'
want "inventory route"             '"/api/inventory"'
want "system route"                '"/api/system"'
want "jobs route"                  '"/api/jobs"'
want "users route"                 '"/api/users"'
want "disks route"                 '"/api/disks"'
want "shares route"                '"/api/shares"'
want "onboarding route"            '"/api/onboarding"'

want "fishkit text token"          '--text:   rgba(244, 248, 252, 0.96)'
want "fishkit accent token"        '--accent:     #7ee8da'
want "fishkit danger token"        '--danger:     #f87171'
want "fishkit warn token"          '--warn:       #fbbf24'
want "whisper hover tint"          '--hover-bg:    rgba(255, 255, 255, 0.05)'
want "hairline token"              '--hairline:'
want "16px glass radius"           '--r-panel: 16px'
want "borderless pill button"      '.pill.primary'
want "ghost pill button"           '.pill.ghost'
want "status banner"               'class="banner'
want "monogram badge"              'class="badge"'
want "section label"               'class="section-label"'
want "audit reason chips"          'REASON_TONE'
want "onboarding fallback"         'onboardData'
want "reduce transparency"         'prefers-reduced-transparency'
want "monogram hue palette"        '#3b82f6'

if command -v bun >/dev/null; then
  bun test tests/portal.test.js
else
  echo "SKIP portal behavior tests (Bun unavailable)"
fi
exit "$fail"
