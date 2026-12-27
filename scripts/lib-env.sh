#!/usr/bin/env bash
# Resolve a public Hemlin setting without printing either value on conflict.
hemlin_env() {
  local suffix=$1 fallback=${2-} current legacy
  local current_key=HEMLIN_$suffix legacy_key=FERRITIN_$suffix
  if current=$(printenv "$current_key"); then
    if legacy=$(printenv "$legacy_key") && [[ $current != "$legacy" ]]; then
      printf '%s and %s disagree\n' "$current_key" "$legacy_key" >&2
      return 2
    fi
    printf '%s\n' "${current:-$fallback}"
  elif legacy=$(printenv "$legacy_key"); then
    printf '%s\n' "${legacy:-$fallback}"
  else
    printf '%s\n' "$fallback"
  fi
}
