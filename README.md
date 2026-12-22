# mcprack-tui

![mcprack-tui](mcprack-tui.svg)

Keyboard driven terminal application for controlling an
[mcprack](https://github.com/VitexSoftware/mcprack) instance. It uses the REST
API `/api/v1`, so the instance may be remote and needs no change. English and
Czech.

## What it does

- **Everyone:** overview, MCP server catalog and subscriptions, access requests,
  own server configuration, private instances, Agent Skills, API tokens, client
  configuration (preview and save), LLM models and usage.
- **Administrators:** servers, users with permissions and subscriptions, access
  requests, templates, private instances of all users, LLM models, backends and
  usage, audit log.

Not covered, use the web UI: chat, installing and testing servers, two-factor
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

## Security

- The token is sent only over https or to this computer. Plain http elsewhere
  needs `MCPRACK_ALLOW_INSECURE=1`. Redirects are not followed.
- Stored secrets are never read or displayed. Because of that, saving the own
  configuration of a server replaces it whole: enter all values to keep. Keys
  which already have a value are marked `+`, and removing one is confirmed.
- A new API token is shown once. Exported files have mode 0600.

## Keys

| Key | Action |
| --- | --- |
| Enter | detail |
| n, e, d | new, edit, delete |
| r, / | refresh, filter |
| i or F2 | actions; possible values in a form |
| F10, F6, F5, Alt-F3, Alt-X | menu, next window, zoom, close, exit |

## Build

```sh
sudo apt install cmake g++ pkgconf gettext python3 libtvision-dev \
     libncurses-dev nlohmann-json3-dev libcurl4-openssl-dev
cmake -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

`dpkg-buildpackage -us -uc -b` makes the Debian package. The design is described
in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## License

MIT
