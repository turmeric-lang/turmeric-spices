#!/usr/bin/env bash
# errors/run.sh -- assert the manifold compile-fail diagnostics (linear handle discipline).
#
# These are compile-FAIL fixtures: each must be REJECTED, for a specific
# reason.  That is the inverse of every other test in the spice, so they live
# outside tests/ -- `tur test tests` recurses and would count each one as a
# suite failure.
#
# "Does not compile" alone lets a fixture drift onto an unrelated diagnostic
# and stop testing its subject, so every assertion pins the code AND a witness
# substring naming the binding at fault.
#
# The last four were accepted, and leaked, when the spice was written; turmeric
# has rejected them since 2026-11-28 (docs/archive/
# linear-values-without-a-binding-are-not-checked.md and
# linear-value-in-a-generic-container-is-not-checked.md).
#
# scripts/run-shard.sh runs this for any spice with an executable
# errors/run.sh.
#
# Usage: errors/run.sh [path/to/tur]
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SPICE_ROOT="$(cd "$HERE/.." && pwd)"
TUR="${1:-${TUR:-tur}}"

cd "$SPICE_ROOT"

fail=0
n=0

# expect_reject <file> <code> <witness> <desc>
#
# Asserts `tur check errors/<file>` reports <code> AND that the diagnostic
# text contains <witness>. Pass "-" as <code> for a diagnostic the compiler
# emits without a TUR-Exxxx tag; the witness is then the whole assertion.
expect_reject() {
  local file="$1" code="$2" witness="$3" desc="$4"
  local out
  n=$((n + 1))
  out="$("$TUR" check "errors/$file" 2>&1)"

  if [ "$code" = "-" ]; then
    if ! printf '%s' "$out" | grep -q 'error:'; then
      echo "not ok $n - $desc"
      echo "    expected an error, but the file compiled clean"
      fail=1
      return
    fi
  elif ! printf '%s' "$out" | grep -q "error \[$code\]"; then
    echo "not ok $n - $desc"
    if printf '%s' "$out" | grep -q "error \["; then
      echo "    expected $code; got:"
      printf '%s\n' "$out" | grep -m3 -o 'error \[TUR-[EW][0-9]*\]: .*' \
        | sed 's/^/      /'
    else
      echo "    expected $code, but the file compiled clean"
    fi
    fail=1
    return
  fi

  if ! printf '%s' "$out" | grep -qF "$witness"; then
    echo "not ok $n - $desc"
    echo "    the fixture was rejected, but not for the expected reason."
    echo "    expected the message to mention: $witness"
    echo "    got:"
    printf '%s\n' "$out" | grep -m3 -o 'error.*' | sed 's/^/      /'
    fail=1
    return
  fi

  echo "ok $n - $desc"
}

echo "# the manifold compile-fail diagnostics (linear handle discipline)"

expect_reject manifold-solid-leak.tur TUR-E0100 \
  'linear value '\''c'\'' dropped without being consumed' \
  'a Solid that is bound and only queried is a leak'
expect_reject manifold-solid-use-after-free.tur TUR-E0101 \
  'linear value '\''c'\'' used after being consumed' \
  'querying a freed Solid is a use-after-consume'
expect_reject manifold-solid-reused-after-op.tur TUR-E0101 \
  'linear value '\''a'\'' used after being consumed' \
  'an operand is gone once an operation has taken it'
expect_reject manifold-solid-same-operand-twice.tur TUR-E0101 \
  'linear value '\''a'\'' used after being consumed' \
  'one handle cannot be both operands of a boolean'
expect_reject manifold-solid-one-branch.tur TUR-E0104 \
  'linear value '\''a'\'' consumed in one branch but not the other' \
  'consuming a Solid in one if-branch only is rejected'
expect_reject manifold-borrowed-solid-consumed.tur TUR-E0109 \
  'borrowed value '\''s'\'' cannot be consumed here' \
  'a ^borrow Solid cannot be freed by the function borrowing it'
expect_reject manifold-solid-vec-leak.tur TUR-E0100 \
  'linear value '\''parts'\'' dropped without being consumed' \
  'a SolidVec that is filled and never consumed is a leak'

expect_reject manifold-solid-result-discarded.tur TUR-E0100 \
  'linear value of type Solid is discarded here' \
  'an operation whose result nobody binds is rejected'
expect_reject manifold-solid-overwritten.tur TUR-E0100 \
  'linear value '\''acc'\'' is overwritten without being consumed' \
  'set! over a Solid that was not consumed is rejected'

expect_reject manifold-solid-temp-lent-to-borrow.tur TUR-E0100 \
  'linear value of type Solid is lent to a ^borrow parameter of '\''volume'\''' \
  'a solid made only to be queried has no owner'
expect_reject manifold-solid-in-struct-field.tur TUR-E0100 \
  'field '\''body'\'' of '\''Part'\'' has linear type Solid' \
  'a non-linear struct cannot hold a Solid'
expect_reject manifold-solid-in-vec-literal.tur TUR-E0110 \
  'Vec keeps its Solid argument where the checker cannot follow it' \
  'a vector literal of solids is rejected'
expect_reject manifold-solid-in-option-dropped.tur TUR-E0100 \
  'linear value '\''maybe'\'' dropped without being consumed' \
  'an Option holding a Solid must be taken apart, not dropped'
expect_reject manifold-mesh-leak.tur TUR-E0100 \
  'linear value '\''m'\'' dropped without being consumed' \
  'a Mesh that is made and only queried is a leak'
expect_reject manifold-mesh-used-after-consumed.tur TUR-E0101 \
  'linear value '\''m'\'' used after being consumed' \
  'a Mesh is gone once mesh->solid has taken it'
expect_reject manifold-section-leak.tur TUR-E0100 \
  'linear value '\''r'\'' dropped without being consumed' \
  'a CrossSection that is made and only measured is a leak'
expect_reject manifold-section-used-after-extrude.tur TUR-E0101 \
  'linear value '\''r'\'' used after being consumed' \
  'a CrossSection is gone once extrude has taken it'
expect_reject manifold-solid-pair-one-field.tur TUR-E0100 \
  "drops its field 'second' of linear type Solid" \
  'reading one half of a SolidPair drops the other'
expect_reject manifold-ray-hits-leak.tur TUR-E0100 \
  'linear value '"'"'h'"'"' dropped without being consumed' \
  'the hits of a ray cast must be freed'
expect_reject manifold-sdf-effectful-callback.tur TUR-E0009 \
  "argument's row {IO} is not a subset of parameter's declared row {}" \
  'a level-set function may not perform effects'
expect_reject manifold-context-leak.tur TUR-E0100 \
  'linear value '"'"'c'"'"' dropped without being consumed' \
  'an ExecContext must be freed'

echo "1..$n"
if [ "$fail" -ne 0 ]; then
  echo "FAILED"
  exit 1
fi
echo "# all $n compile-fail fixtures fired as expected"
