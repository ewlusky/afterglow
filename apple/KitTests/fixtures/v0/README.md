# Hub fixtures, v0

Made by hand on 29 Dec 2026 from the Codable shapes of `apple/Kit/GlowHub.swift` (ADR-001 D1: no behaviour change yet).
They are made-up: no device's saved state is in the repository.

- `hub-empty.json` – `{}`: an absent book is today's stage.
- `hub-two.json` – two instances (a generator on seat 0, a control), two device bindings and one stash entry.
- `hub-damaged.json` – one good instance, one corrupt element, one instance with no id, one more good instance: the
  good ones decode, the rest are dropped.

Still owed by the Slice 0 corpus task: real saved blobs from a current build (`desk.dials.v1`, `desk.bench.v1`,
`stage.*.v1`, `loops.song`, and a first `loops.hub.json` once the sidecar exists), captured on a simulator or device
before the format changes.
