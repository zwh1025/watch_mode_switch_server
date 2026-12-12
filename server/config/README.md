# Server configuration

M1 uses command-line flags:

```bash
./watch_server --port 8888 --bind 0.0.0.0 --log server.log --heartbeat-timeout 90
```

M2 will add `server.ini` parsing for policy thresholds, intervals, database path, etc.
