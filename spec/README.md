# Cross-language specs

A module written in more than one language has a folder here, `spec/<module>/`, that every
language implements and tests against:

- `README.md`: the contract, in plain words (inputs, outputs, errors, edge cases). It is the
  source of truth; when a language disagrees with it, the language is wrong.
- `vectors/*.json` (or one `vectors.json`): test cases as data, `input` and `expected` per case.
  Each language's tests read these files from `spec/<module>/` (by a path relative to the
  repository root), so a new case is added once and checked everywhere.

A module that exists in one language only needs no spec folder until a second language arrives.
