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
  running the installed `mcprack-sync-*` tools.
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
own model. The token needs the `llm:access` scope. It is a plain conversation
with the model: no MCP tools, skills or attachments.

*LLM → Saved chats* reopens or deletes conversations. They are kept on this
computer in `~/.local/share/mcprack-tui/chats/`, separately for each instance,
in files only you can read. They are not the history of the web chat.

## Sync menu

At startup the application looks for `mcprack-sync-*` tools in `PATH` and offers
each in the *Sync* menu; without any there is no menu. A chosen tool runs `sync`
with the URL and token of this application and its output is shown in a window.

- Some tools (Hermes, omp, in some cases Cline and Vibe) store the given token
  in the configuration of the client, for its MCP servers. On an OAuth instance
  that token needs `proxy:access`, which *Terminal application* tokens lack.
- With `--envfile`, the hourly timer of a tool still uses `client.env` and
  switches the client back.

## Agents menu

Cline, Hermes, Claude Code, Codex and omp found in `PATH` are offered in the *Agents*
menu; without any there is no menu. Each runs in its own terminal window, started
in the directory mcprack-tui was started from, with your environment except
`MCPRACK_TOKEN`.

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
- Saved chats are not encrypted.

## Keys

| Key | Action |
| --- | --- |
| Enter | detail |
| n, e, d | new, edit, delete |
| r, / | refresh, filter |
| i or F2 | actions; possible values in a form |
| F10, F6, F5, Alt-F3, Alt-X | menu, next window, zoom, close, exit |
| in a chat: Enter, Ctrl-Enter or Alt-Enter, Esc | send, new line, stop the answer |

## Build

```sh
sudo apt install cmake g++ pkgconf gettext python3 libtvision-dev tvterm-core-dev \
     libncurses-dev nlohmann-json3-dev libcurl4-openssl-dev
cmake -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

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

    pkg install curl gettext-runtime libvterm tvision \
        cmake-core gettext-tools nlohmann-json pkgconf python3
    sh freebsd/build-pkg.sh

The result is in `dist/`. FreeBSD has no `tvterm` package, so the script
downloads it and links it in statically.

## License

MIT
