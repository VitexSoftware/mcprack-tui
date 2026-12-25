# Architecture

```
main ── AppShell (menu, windows, idle)
          ├─ StatusView, EntityListView ─ EntityDetailView
          ├─ EntityRegistry   what the lists, forms and actions are
          ├─ Operations       workflows that do not fit the registry
          ├─ FormDialog, Dialogs
          ├─ ChatWindow (TranscriptView, ChatInput), SavedChats
          │    ├─ Chat         stream parser, saved conversations
          │    └─ Markdown     answer to styled lines (md4c)
          ├─ SyncWindow ─ SyncTools   runs mcprack-sync-*
          ├─ AgentWindow ─ AgentTools terminals running coding agents (tvterm)
          ├─ BroadcastWindow (CheckList), ComparisonsWindow
          │    └─ Comparison   records, summary, export, sending queue
          └─ ApiClient / AsyncApiQueue ── libcurl ── mcprack /api/v1
```

- **`core` library** (`ApiClient`, `Caterpillar`, `Chat`, `Comparison`, `Fields`, `Markdown`, `Paste`, `Settings`, `SyncTools`, `AgentTools`, `Util`, `i18n`) does not
  use Turbo Vision and is what the tests cover.
- **`AppDeskTop`** draws the looper of the mcprack logo on the background, from
  the pixels of `pida.svg` copied into the source.
- **`ApiClient`** makes one blocking request; used for changes, so that the
  result is known before the dialog closes. **`AsyncApiQueue`** loads data
  without blocking and is pumped from `idle()`. A view gives its callbacks a
  weak "alive" token; an answer for a closed window is dropped.
- **`EntityRegistry`** describes each entity by data: paths, key, columns,
  fields, actions. A simple new entity needs only an entry there.
- **Administrator commands** are enabled by `/me`. This is only convenience: the
  server decides. Turbo Vision restores the command set when a dialog closes,
  so `idle()` applies the state again. Only commands below 256 can be disabled.

## Widgets

- Check boxes, input lines, drop-down lists and the search line come from
  `tvision-widgets` (`tvw::`). Local ones remain where the library has no
  match: `SimpleListViewer` (header row, horizontal bar), `CheckList` in the
  shared prompt and the benchmark wizard (a master box which stays in place,
  items keep their state), `AppButton` and `RepeatButtons`.
- The check boxes of LLM models are text in the rows. `EntityListView` keeps
  the ids of the *unchecked* models, so that a new model is checked and the
  choice survives the filter and a refresh. `checkedModels()` and `gridCells()`
  (both in `core`) choose the models of *Chat all* and place their windows.

## Chat and Sync

- `Caterpillar` is the looper of the web chat as one row of text. It gets the
  time from the caller; `ChatWindow::pump()` redraws only the status row, and
  only when the picture changes.
- The web chat (`/chat/api/*`) refuses API tokens, so chat uses the LLM gateway
  `POST /llm/v1/chat/completions` with server-sent events.
- A chat with a group uses `POST /api/v1/chat/complete` (not streamed) and
  `POST /api/v1/chat/tool` instead. `ChatWindow` runs the loop as a `Turn`: one
  model step, then its calls one by one, at most 15 steps. The server does not
  enforce approval, so no call is sent before `decide()` or an earlier *Always*.
- While a turn is asking, `ApprovalPanel` and its buttons replace the input.
  `viewable_` gates *Allow*: never allow a call which cannot be read in full.
  `focusDefault()` focuses *Deny* then; never select the hidden input.
- `requestMessages()` sends a tool result only together with its call, and
  answers a call which never ran, so that a stopped turn leaves a valid history.
- `layout()` remembers the focus before placing the views: showing or hiding a
  button moves it.
- Every chat window has its own `AsyncApiQueue`: the shared one runs one request
  at a time. `idle()` pumps every window implementing `Pumped`.
- A window destroyed while a modal dialog is open leaves Turbo Vision with a
  dangling focus. Deleting an open conversation therefore only `discard()`s its
  window; it is destroyed after the dialog closes. Never hide a window before
  destroying it.
- Sync tools are spawned without a shell; URL and token go through the
  environment, never as arguments.
- `openAgent()` synchronises first (`syncToolFor()`, `relayRefuses()`) and the
  window opens from `SyncWindow::onDone`. That is called inside `pump()`, so
  the action waits in `deferred_` until `idle()` runs outside any dialog or menu.
  Reset and the benchmark call `newAgent()` and do not synchronise again.

## Agents

- The widget is `tvterm-core` (package `tvterm-core-dev`). It can only start
  `$SHELL` without arguments, so `AgentWindow` points `SHELL` at
  `/proc/self/exe`; `runAgentLauncher()`, first in `main()`, restores the
  environment, removes `MCPRACK_TOKEN`, closes inherited descriptors and execs
  the agent.
- `idle()` broadcasts `cmTerminalCheck`, on which terminals redraw.
- Agent windows belong to no instance, so changing the connection keeps them.

## Shared prompt

- `AgentWindow` and `ChatWindow` implement `PromptTarget`. `Broadcaster` (in
  `core`, tested with fake targets) records the attempt, sends, and holds back
  chats until the previous one has answered. Targets are looked up by id each
  time, so a window closed meanwhile is just not found. `idle()` pumps it.
- tvterm has no call for pasting text. `AgentWindow` wraps the terminal
  emulator it is given: the wrapper watches for bracketed paste
  (`ESC[?2004h/l`), and writes queued text when an empty key event wakes it.
  The queue is shared between threads.
- Control characters are removed from the text, so that it cannot end the paste.
  Enter follows about 300 ms later: many agents take an Enter arriving with the
  paste as part of the text.
- Reset opens the new agent window with the id, place and number of the old one
  before destroying the old one; if the agent cannot be started, the old window
  stays.

## Model benchmark

- The tasks, their checks and the runner are Python (`benchmark/`), so that a
  task can be added without rebuilding the application. `tasks.list` holds the
  names and titles for the dialogs.
- `Benchmark.cpp` only asks for models, tasks and repetitions. The run is an
  `AgentWindow` executing `bench.py`, with the job (URL, token, choice) in its
  environment. Such a window is not a target of the shared prompt.
- A run writes `results.jsonl` and `report.md`, and one comparison record per
  task in the store of `ComparisonStore`.
- `Results.cpp` (in `core`) loads and compares saved runs and turns fenced code
  blocks of an answer into files. File names from a model are reduced to a plain
  name, and nothing is overwritten. `Handover.cpp` writes the results for a chat
  or an agent and builds the prompt.
- Model-written code is run only in `bwrap`, with `--new-session` and no stdin,
  so that it cannot type into the terminal.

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
