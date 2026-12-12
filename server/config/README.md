# Server configuration

The server reads a strict INI file. Unknown sections, unknown keys, duplicate
keys, and invalid values are rejected at startup.

```bash
./build/server/watch_server --config server/config/server.ini
```

Validate without starting the network:

```bash
./build/server/watch_server --config server/config/server.ini --check-config
```

Command-line options override file values. See `--help` for the full list.

Local overrides can use `server/config/server.local.ini`; it is ignored by git.
