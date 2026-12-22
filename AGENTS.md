# mcprack-tui

Turbo Vision client of the mcprack REST API, C++17. Read
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) before changing anything.

- Do not change the mcprack server from here; its API is given.
- Never test against client or production instances. Run mcprack locally with a
  test database.
- Never display, log or request (`reveal`) stored secrets.
- Deleting and revoking always asks for confirmation, with "No" as the default.
- Every text for the user goes through `_()`. Update `po/cs.po` with `xgettext`
  and `msgmerge`, never by position. Menu hot letters must be ASCII and unique
  within a menu; list buttons hold about 8 characters.
- Every dialog class must initialise `TWindowInit(&TDialog::initFrame)`.
- Before finishing: a build with `-fsanitize=address,undefined`, `ctest`, and
  the screens in 80x24.
