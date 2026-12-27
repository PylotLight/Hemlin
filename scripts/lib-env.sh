#!/usr/bin/env bash
# Resolve a public Hemlin setting without printing its value.
hemlin_env() {
  local suffix=$1 fallback=${2-} value
  if value=$(printenv "HEMLIN_$suffix"); then
    printf '%s\n' "$value"
  else
    printf '%s\n' "$fallback"
  fi
}
