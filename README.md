# mcprack-tui

![mcprack-tui](mcprack-tui.svg)

Keyboard driven terminal application for controlling an
[mcprack](https://github.com/VitexSoftware/mcprack) instance. It uses the REST
API `/api/v1`, so the instance may be remote and needs no change. English and
Czech.

![Screenshot of mcprack-tui 0.2.0 with agent terminals, a chat window and the model picker](mcprack-tui-0.2.0.png)

## What it does

- **Everyone:** overview, MCP server catalog and subscriptions, access requests,
  own server configuration, private instances, Agent Skills, API tokens, client
  configuration (preview and save), LLM models and usage, chat with a model,
  running the installed `mcprack-sync-*` tools, sending one prompt to several
  chats and agents and rating the results.
- **Administrators:** servers, users with permissions and subscriptions, access
  requests, templates, private instances of all users, LLM models, backends and
  usage, audit log.

Not covered, use the web UI: installing and testing servers, two-factor
login setup, training data, and the environment and secrets of a server.

## Connection

Users create a token in the web UI under *API tokens*, purpose *Terminal
application (mcprack-tui)* (mcprack 1.13 or newer). It does not cover the
*API tokens* screen or administration. For `tokens:manage` or `admin:*`, or with
an older mcprack, use `mcprack user token create` on the server or
`POST /api/v1/tokens`. A token needs `profile:read` so that an administrator is
recognised. On the first start the application asks for the URL and the token.

See the [documentation](https://github.com/VitexSoftware/mcprack-doc-en/blob/main/source/clients/mcprack-tui.rst)
for the scope of each task ([česky](https://github.com/VitexSoftware/mcprack-doc-cs/blob/main/source/clients/mcprack-tui.rst)).

| Priority | Source |
| --- | --- |
| 1 | environment variables |
| 2 | `~/.config/mcprack/client.env` (written with mode 0600) |
| 3 | `/etc/mcprack/client.env` |

```sh
MCPRACK_URL=https://mcprack.example.com
MCPRACK_TOKEN=mcpk_...
```

One run controls one instance, always shown in the status line. Choose another
with `mcprack-tui --envfile=other.env`; only that file is then used.

## Chat

*LLM → New chat* opens a chat window; several may answer at once, each with its
own model. In *LLM → Models* the *Chat* button (or `c`) starts one with the
selected model. Every row starts with a check box, toggled with Space or a click;
the one in the header switches all the shown rows. *Chat all* (or `a`) opens a
new chat with every model that is both shown (see the filter) and checked, lays
them side by side and opens the shared prompt next to them, so that one
assignment can be sent to all of them. Nothing is sent by itself. The token needs the `llm:access` scope. It is a plain conversation
with the model: no skills or attachments, and no MCP tools unless you choose a
group. While an answer is awaited
a looper caterpillar crawls to and fro in the status row of the window.

Answers are formatted from Markdown: headings, emphasis, lists, quotes, code
blocks, tables and links. *F4* (or *LLM → Formatted / source text*) switches the
window to the source and back. *Copy*, *Save* and the saved files always keep
the source. The name above a prompt tells when it was sent. The name above an
answer tells when it arrived, how long you waited for it, from sending to its end,
and how long until its first text (a chat with a group does not stream, so there
the first text comes with a whole step). The status row repeats the wait.

The bar at the right of the status row shows how much of the context of the
model the conversation takes, when the server tells the size of that context and
the window is wide enough. It follows the tokens the server counted for the last
answer; `~` marks a value which is (partly) estimated by this client.

### MCP tools in a chat

*LLM → MCP server group* (or the *Group* button) offers the model the tools of
the servers in one of your groups. Groups are created on the *Groups* page of the
web interface. The token needs the `chat:access` and `llm:access` scopes. The server must provide
the `/api/v1/groups` and `/api/v1/chat` endpoints.

A tool never runs by itself. A framed panel takes the place of the input and
shows the call and its arguments, yellow, or red for a destructive tool, with the
buttons *Allow*, *Always*, *Deny* and *Stop*. The window title gets `(?)` and the
terminal bell rings. *Deny* has the focus and only Space presses it, so an Enter
typed into the message answers nothing; *LLM → Allow* or *Deny the tool call* do
the same from the menu. *Always* holds for that tool in that window and is not
offered for a destructive one. A call which a low window cannot show in full,
neither in the panel nor in the transcript, can only be denied until the window
is enlarged. The approval is asked by this client:
the server runs whatever a token with `chat:access` sends it. The answer arrives
at once, not word by word. The group and the tool calls are saved with the chat.

*LLM → Saved chats* reopens or deletes conversations. They are kept on this
computer in `~/.local/share/mcprack-tui/chats/`, separately for each instance,
in files only you can read. They are not the history of the web chat.

## Shared prompt and results

*LLM → Shared prompt* sends the same text to every checked chat and agent
window. *All windows* checks or unchecks them all; a new window is checked.
Finished agents and chats which are still answering are skipped. With *Chats one
after another* (on by default) a chat gets the prompt when the previous one has
answered, so that models on the same hardware do not slow each other down.

*Reset* returns the checked windows to the initial state, after a confirmation:
an agent is stopped and started again in the same window, a chat starts a new
conversation (the old one stays saved).

Every sending is recorded with the exact prompt and one row for each window.
For a chat the model, the answer, the times and the tokens are filled in. For an
agent only its name and the time of sending are known: enter its model and
settings yourself. *Results* rates each attempt (solved, partly, failed) with a
note, summarises them by model or agent and settings, and exports Markdown or
CSV. The records are in `~/.local/share/mcprack-tui/comparisons/`, separately for
each instance, in files only you can read.

What the results do and do not show:

- A chat without a group has no MCP tools or skills: it shows what the model
  alone can do, an
  agent what the whole setup can do. The summary keeps them apart.
- One attempt proves nothing, answers differ. Look at the number of attempts.
- Times depend on other load on the model server, and on its hardware. They do
  not carry over to another installation.
- The application cannot tell that an agent waits for a confirmation (permission,
  trusting a folder). The prompt with its Enter could **confirm the preselected
  choice**, so uncheck such a window first.
- Text already typed into an agent is sent together with the shared prompt.

## Model benchmark

*LLM → Model benchmark* sends the same set of tasks to the chosen models of
the LLM gateway, each task once, three or five times. A wizard asks for the
models, the tasks, the number of repetitions and a note; finished steps can be
revisited before the test starts. The run has its own
terminal window, one request at a time; closing the window stops it. The tasks
are: order data from an e-mail as JSON, a Python function with hidden tests, a
contract with amendments, a question the text does not answer, a scheduling
puzzle and a reply to a customer. Their texts are in Czech.

Most answers are checked automatically. *LLM → Benchmark results* shows for
each model and task how many attempts passed, the median time and what failed.
Each run is kept in `~/.local/share/mcprack-tui/benchmarks/` and also appears in
the results of the shared prompt, where a verdict and a note can be changed by
hand.

- The check of the reply to a customer looks only at its form (length, required
  data). Read the answers before judging the language.
- The test of the Python function runs the code written by the model. It runs
  only inside `bwrap`, without network and with read-only access to the system
  directories, in a systemd user scope that limits the memory and the number of
  processes; without bubblewrap or a user systemd it is not rated.
- The benchmark needs `python3`. The token is passed in the environment of the
  runner, never as an argument.

The command line variant of a report: `bench.py --report DIRECTORY` rates a
recorded run again, for example after a check was improved.

## Keeping and comparing runs

Each benchmark run keeps `results.jsonl`, `report.md` and `run.json` (date,
models, wording of the tasks, and your note about hardware and settings, asked
before the run). *LLM → Compare runs* puts two runs side by side and says
where a model got better or worse; it warns when the wording of a task changed
or was not stored.

## Passing results to a model, and files from models

*LLM → Hand results to a window* takes a benchmark run or the results of the
shared prompt and gives them to an open chat or agent with your task, for
example "make an SVG chart and a CSV table".

- An **agent** gets the paths of `report.md` and `results.csv` and a directory
  to save into. That directory is outside its working directory, so the agent
  may ask for permission.
- A **chat** has no file tools. It gets the results in the message and is asked
  for fenced code blocks, which are saved as files when the answer ends. The
  files of any other answer are saved with *LLM → Save files from the answer*.
  An existing file is never overwritten.

*LLM → Saved files* lists them, newest first. They are in
`~/.local/share/mcprack-tui/artifacts/`, separately for each instance.

The results quote answers of the tested models, and a model may have written
instructions into them. The prompt tells the receiver to treat them as data,
which is no guarantee: watch what an agent does with them. Look at a saved file
before you open it in another program.

## Sync menu

At startup the application looks for `mcprack-sync-*` tools in `PATH` and offers
each in the *Sync* menu; without any there is no menu. A chosen tool runs `sync`
with the URL and token of this application and its output is shown in a window.

- Some tools (Hermes, omp, in some cases Cline and Vibe) store the given token
  in the configuration of the client, for its MCP servers. On an OAuth instance
  that token needs `proxy:access`. Newer *Terminal application* presets include
  it; tokens created before keep their scopes, so create a new one.
- With `--envfile`, the hourly timer of a tool still uses `client.env` and
  switches the client back.

## Agents menu

Cline, Hermes, Claude Code, Codex, omp, Mistral Vibe and GitHub Copilot CLI found
in `PATH` are offered in the *Agents* menu; without any there is no menu. Each runs in its own terminal window, started
in the directory mcprack-tui was started from, with your environment except
`MCPRACK_TOKEN`.

Before the window opens, the agent is prepared: the application asks mcprack
whether the token may use the MCP servers and runs the agent's `mcprack-sync-*`
tool (for Claude Code `mcprack-sync-claude --claude-code`) without asking.
The synchronisation window closes when it succeeds. When the tool is missing,
the token lacks `proxy:access` or the synchronisation fails, you are told why
and may start the agent as it is. *Stop* in the synchronisation window cancels
the start. With `--envfile` you are asked before the configuration is written.

GitHub Copilot CLI has no `mcprack-sync-*` tool yet, so it always starts as it
is, with its own configuration (`~/.copilot/mcp-config.json`).

The configuration written this way holds the token of this application (except
where the agent signs in by OAuth), so **the agent can use every right of that
token**. Do not run agents with an administrator's token. On an OAuth instance
Claude Code signs in by itself: type `/mcp` in it.

While a terminal window is focused, the application keeps its own shortcuts
(Alt-X, F10, F5, F6, Alt-F3). *Alt-End* sends every key to the agent and gives
them back. Closing a window with a running agent, or quitting, asks first. When
an agent ends, its output stays until you press a key.

## Security

- The token is sent only over https or to this computer. Plain http elsewhere
  needs `MCPRACK_ALLOW_INSECURE=1`. Redirects are not followed.
- Stored secrets are never read or displayed. Because of that, saving the own
  configuration of a server replaces it whole: enter all values to keep. Keys
  which already have a value are marked `+`, and removing one is confirmed.
- A new API token is shown once. Exported files have mode 0600.
- Saved chats and recorded results are not encrypted. An export contains the
  prompts and answers.

## Keys

| Key | Action |
| --- | --- |
| Enter | detail |
| n, e, d | new, edit, delete |
| r, / | refresh, filter (applied while typing, Esc clears it) |
| in LLM models: c, Space, a | chat, check the model, chat with all checked |
| i or F2 | actions; possible values in a form |
| F10, F6, F5, Alt-F3, Alt-X | menu, next window, zoom, close, exit |
| in a chat: Enter, Ctrl-Enter or Alt-Enter, Esc | send, new line, stop the answer |
| in a chat: F4 | formatted answers or their source |
| in the shared prompt: Enter, Ctrl-Enter or Alt-Enter | send, new line |

## Build

```sh
sudo apt install cmake g++ pkgconf gettext python3 libtvision-dev libtvision-widgets-dev tvterm-core-dev \
     libncurses-dev nlohmann-json3-dev libcurl4-openssl-dev libmd4c-dev
make          # compile into build/
make test     # run the tests
make run ARGS=--envfile=test.env
```

Widgets come from
[tvision-widgets](https://github.com/VitexSoftware/tvision-widgets) (0.2.1 or
newer); `libtvision-widgets-dev` is in <https://repo.vitexsoftware.com/>.

`make run` without `ARGS` uses your usual settings. `make help` lists the other
targets.

`dpkg-buildpackage -us -uc -b` makes the Debian package. The design is described
in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## FreeBSD

A package for FreeBSD 15 on amd64 is attached to the
[releases](https://github.com/VitexSoftware/mcprack-tui/releases). It is not
signed; compare it with the published SHA-256 before installing:

    sha256 -c "$(awk '{print $NF}' mcprack-tui-*.pkg.sha256)" mcprack-tui-*.pkg
    pkg install ./mcprack-tui-*.pkg

Dependencies come from the official FreeBSD repository. The package is built on
FreeBSD 15.2.

To build it, on FreeBSD:

    pkg install curl gettext-runtime libvterm md4c tvision \
        cmake-core gettext-tools nlohmann-json pkgconf python3
    sh freebsd/build-pkg.sh

The result is in `dist/`. FreeBSD has no `tvterm` or `tvision-widgets`
package, so the script downloads them and links them in statically.

## License

MIT
