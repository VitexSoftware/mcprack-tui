# Architecture

```
main ── AppShell (menu, windows, idle)
          ├─ StatusView, EntityListView ─ EntityDetailView
          ├─ EntityRegistry   what the lists, forms and actions are
          ├─ Operations       workflows that do not fit the registry
          ├─ FormDialog, Dialogs
          ├─ ChatWindow (TranscriptView, ChatInput), SavedChats
          │    └─ Chat         stream parser, saved conversations
          ├─ SyncWindow ─ SyncTools   runs mcprack-sync-*
          ├─ AgentWindow ─ AgentTools terminals running coding agents (tvterm)
          └─ ApiClient / AsyncApiQueue ── libcurl ── mcprack /api/v1
```

- **`core` library** (`ApiClient`, `Chat`, `Fields`, `Settings`, `SyncTools`, `AgentTools`, `Util`, `i18n`) does not
  use Turbo Vision and is what the tests cover.
- **`ApiClient`** makes one blocking request; used for changes, so that the
  result is known before the dialog closes. **`AsyncApiQueue`** loads data
  without blocking and is pumped from `idle()`. A view gives its callbacks a
  weak "alive" token; an answer for a closed window is dropped.
- **`EntityRegistry`** describes each entity by data: paths, key, columns,
  fields, actions. A simple new entity needs only an entry there.
- **Administrator commands** are enabled by `/me`. This is only convenience: the
  server decides. Turbo Vision restores the command set when a dialog closes,
  so `idle()` applies the state again. Only commands below 256 can be disabled.

## Chat and Sync

- The web chat (`/chat/api/*`) refuses API tokens, so chat uses the LLM gateway
  `POST /llm/v1/chat/completions` with server-sent events.
- Every chat window has its own `AsyncApiQueue`: the shared one runs one request
  at a time. `idle()` pumps every window implementing `Pumped`.
- A window destroyed while a modal dialog is open leaves Turbo Vision with a
  dangling focus. Deleting an open conversation therefore only `discard()`s its
  window; it is destroyed after the dialog closes. Never hide a window before
  destroying it.
- Sync tools are spawned without a shell; URL and token go through the
  environment, never as arguments.

## Agents

- The widget is `tvterm-core` (package `tvterm-core-dev`). It can only start
  `$SHELL` without arguments, so `AgentWindow` points `SHELL` at
  `/proc/self/exe`; `runAgentLauncher()`, first in `main()`, restores the
  environment, removes `MCPRACK_TOKEN`, closes inherited descriptors and execs
  the agent.
- `idle()` broadcasts `cmTerminalCheck`, on which terminals redraw.
- Agent windows belong to no instance, so changing the connection keeps them.

## Rules of the API worth remembering

- `PUT /admin/users/{id}`: `permissions` **allows** every server missing from
  the map. Always send all of them.
- `PUT` of a server override replaces all its values.
- `PUT /admin/servers/{id}` with `env` but no `secrets` removes the secrets. The
  application sends neither.
- An edit sends only the changed fields.
- Never request `reveal` and never log a token.

## Tests

`ctest` runs `core` (no network) and `api` (against a fake HTTP server in
`tests/run_api_check.py`: errors, timeout, paging, redirects, http refusal).
The user interface has no automated test; try changes against a locally run
mcprack with a test database.
