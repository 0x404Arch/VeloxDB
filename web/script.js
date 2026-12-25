/* VeloxDB — Standalone Interactive Script (Pure Vanilla JS, Zero Dependencies) */
(function () {
  "use strict";

  const reducedMotion = window.matchMedia(
    "(prefers-reduced-motion: reduce)",
  ).matches;

  /* ---------------- Data ---------------- */
  const HERO_TERMINAL_LINES = [
    { kind: "comment", text: "# works with any Redis client" },
    { kind: "cmd", cmd: "SET", key: "user:1", val: '"john doe"' },
    { kind: "ok", text: "OK" },
    { kind: "cmd", cmd: "EXPIRE", key: "user:1", val: "3600" },
    { kind: "num", text: "(integer) 1" },
    { kind: "cmd", cmd: "CLUSTER KEYSLOT", key: "user:{1}" },
    { kind: "num", text: "(integer) 9842" },
    { kind: "cmd", cmd: "INFO", val: "stats" },
    { kind: "info", text: "total_commands_processed:8" },
    { kind: "info", text: "instantaneous_ops_per_sec:0" },
  ];

  const FEATURE_ICONS = {
    resp: '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M12 22v-5"/><path d="M9 8V2"/><path d="M15 8V2"/><path d="M18 8v5a4 4 0 0 1-4 4h-4a4 4 0 0 1-4-4V8Z"/></svg>',
    loop: '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M22 12h-2.48a2 2 0 0 0-1.93 1.46l-2.35 8.36a.25.25 0 0 1-.48 0L9.24 2.18a.25.25 0 0 0-.48 0l-2.35 8.36A2 2 0 0 1 4.49 12H2"/></svg>',
    pipeline:
      '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M4 14a1 1 0 0 1-.78-1.63l9.9-10.2a.5.5 0 0 1 .86.46l-1.92 6.02A1 1 0 0 0 13 10h7a1 1 0 0 1 .78 1.63l-9.9 10.2a.5.5 0 0 1-.86-.46l1.92-6.02A1 1 0 0 0 11 14z"/></svg>',
    sharding:
      '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m12.83 2.18a2 2 0 0 0-1.66 0L2.6 6.08a1 1 0 0 0 0 1.83l8.58 3.91a2 2 0 0 0 1.66 0l8.58-3.9a1 1 0 0 0 0-1.83Z"/><path d="m22 17.65-9.17 4.16a2 2 0 0 1-1.66 0L2 17.65"/><path d="m22 12.65-9.17 4.16a2 2 0 0 1-1.66 0L2 12.65"/></svg>',
    aof: '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><line x1="22" x2="2" y1="12" y2="12"/><path d="M5.45 5.11 2 12v6a2 2 0 0 0 2 2h16a2 2 0 0 0 2-2v-6l-3.45-6.89A2 2 0 0 0 16.76 4H7.24a2 2 0 0 0-1.79 1.11z"/><line x1="6" x2="6.01" y1="16" y2="16"/><line x1="10" x2="10.01" y1="16" y2="16"/></svg>',
    rdb: '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/><path d="M14 2v4a2 2 0 0 0 2 2h4"/><path d="M10 12a1 1 0 0 0-1 1v1a1 1 0 0 1-1 1 1 1 0 0 1 1 1v1a1 1 0 0 0 1 1"/><path d="M14 18a1 1 0 0 0 1-1v-1a1 1 0 0 1 1-1 1 1 0 0 1-1-1v-1a1 1 0 0 0-1-1"/></svg>',
    expiry:
      '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><line x1="10" x2="14" y1="2" y2="2"/><line x1="12" x2="15" y1="14" y2="11"/><circle cx="12" cy="14" r="8"/></svg>',
    metrics:
      '<svg class="icon c-primary" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><ellipse cx="12" cy="5" rx="9" ry="3"/><path d="M3 5V19A9 3 0 0 0 21 19V5"/><path d="M3 12A9 3 0 0 0 21 12"/></svg>',
  };

  const FEATURES = [
    {
      id: "resp",
      index: "01",
      title: "Redis Compatible",
      description:
        "TCP server with incremental RESP request parsing (arrays of bulk strings) and a centralized RESP encoder for all reply types. Supports GET, SET, DEL, EXPIRE, TTL, INFO, and CLUSTER commands.",
      detail: "RESP arrays + centralized encoder",
      wide: true,
    },
    {
      id: "loop",
      index: "02",
      title: "Event Loop & Per-Shard Locks",
      description:
        "Single-threaded non-blocking event loop over a Redis-style hash-slot-sharded store with one mutex and one background TTL scanner thread per shard.",
      detail: "epoll (Linux) / kqueue (macOS)",
      wide: false,
    },
    {
      id: "pipeline",
      index: "03",
      title: "Pipelined I/O",
      description:
        "Per-connection input/output buffers parse one or more commands per read and accumulate replies with partial-write handling until drained.",
      detail: "connection.inbuf / outbuf",
      wide: false,
    },
    {
      id: "sharding",
      index: "04",
      title: "16,384 Hash Slots & Live Resharding",
      description:
        "Keys map via CRC16(key) % 16384 with {hash-tag} support. Migrate individual slots with CLUSTER SETSLOT or rebalance the entire store with CLUSTER RESHARD without restart.",
      detail: "Zero-restart slot migration",
      wide: true,
    },
    {
      id: "aof",
      index: "05",
      title: "Queue-Based AOF Persistence",
      description:
        "Dedicated writer thread drains batched write commands into a human-readable one-command-per-line log with always, everysec, and no fsync modes plus legacy RESP migration.",
      detail: "AOF v2 + writer thread",
      wide: true,
    },
    {
      id: "rdb",
      index: "06",
      title: "Atomic JSON RDB Snapshots",
      description:
        "Background thread periodically dumps the keyspace as JSON via temporary file, fsync, and atomic rename. Crash recovery loads the snapshot then replays the AOF.",
      detail: "temp file + fsync + rename",
      wide: false,
    },
    {
      id: "expiry",
      index: "07",
      title: "Lazy + Active TTL Expiry",
      description:
        "Expired keys are blocked on access and actively swept per shard in bounded chunks every TTL_SCAN_INTERVAL_MS so handlers stay responsive.",
      detail: "Scanner thread per shard",
      wide: false,
    },
    {
      id: "metrics",
      index: "08",
      title: "Atomic Runtime Metrics",
      description:
        "Lock-free std::atomic counters feed INFO across server, clients, memory, stats, commandstats, cluster, and keyspace sections.",
      detail: "Zero external dependencies · C++17",
      wide: true,
    },
  ];

  const FLOW_STAGES = [
    {
      id: "client",
      step: "01",
      label: "Redis Client",
      sublabel: "TCP :6379",
      group: "io",
      summary:
        "redis-cli or any Redis client sends RESP arrays of bulk strings.",
      detail:
        "Partial commands remain buffered inside connection.inbuf until the remaining bytes arrive over TCP.",
    },
    {
      id: "poller",
      step: "02",
      label: "Poller / Event Loop",
      sublabel: "epoll · kqueue",
      group: "io",
      summary:
        "Single-threaded non-blocking poller accepts sockets and runs recv()/send().",
      detail:
        "Platform I/O abstraction uses epoll on Linux and kqueue on macOS, appending inbound bytes to connection.inbuf.",
    },
    {
      id: "parser",
      step: "03",
      label: "Incremental Parser",
      sublabel: "Pipelined RESP",
      group: "io",
      summary:
        "Parses one or more pipelined commands from a single socket read.",
      detail:
        'Returns either a decoded command struct or "need more bytes" without blocking the event loop.',
    },
    {
      id: "dispatch",
      step: "04",
      label: "Command Registry",
      sublabel: "handle_command()",
      group: "io",
      summary: "Routes GET, SET, DEL, EXPIRE, TTL, INFO, and CLUSTER commands.",
      detail:
        "Records atomic commandstats timings and error counts, then formats replies through the centralized RESP encoder.",
    },
    {
      id: "store",
      step: "05",
      label: "Sharded Store",
      sublabel: "16,384 hash slots",
      group: "store",
      summary:
        "Maps slot = CRC16(key) % 16384 to its owning shard behind per-shard mutexes.",
      detail:
        "Reads and writes take a shared routing lock, resolve slot_owners[slot], and lock only that shard. Lazy expiry plus per-shard scanner threads keep TTLs clean.",
    },
    {
      id: "queue",
      step: "06",
      label: "AOF Queue",
      sublabel: "aof_append()",
      group: "persist",
      summary:
        "Successful write commands are encoded and enqueued off the hot path.",
      detail:
        "Returns immediately after enqueue in everysec and no modes; waits for fsync confirmation only when AOF_SYNC=always.",
    },
    {
      id: "aof",
      step: "07",
      label: "AOF Writer Thread",
      sublabel: "appendonly.aof",
      group: "persist",
      summary:
        "Dedicated thread drains queued command lines in batched write() calls.",
      detail:
        "Applies always (per-batch fsync), everysec (~1s background fsync), or no (OS flushing). Supports automatic legacy RESP migration.",
    },
    {
      id: "rdb",
      step: "BG",
      label: "RDB Snapshot Thread",
      sublabel: "dump.json",
      group: "persist",
      summary:
        "Periodically captures the live keyspace every RDB_INTERVAL seconds.",
      detail:
        "Writes UTF-8/hex JSON to a temporary file, calls fsync(), and atomically renames over RDB_PATH so crashes never leave a partial snapshot.",
    },
    {
      id: "write",
      step: "08",
      label: "Output Buffer",
      sublabel: "connection.outbuf",
      group: "io",
      summary:
        "Appends centralized RESP reply and drains via non-blocking send().",
      detail:
        "Handles partial writes cleanly and registers write interest with the poller until the entire reply buffer finishes sending.",
    },
  ];

  const FLOW_CYCLE_ORDER = [
    "client",
    "poller",
    "parser",
    "dispatch",
    "store",
    "queue",
    "aof",
    "rdb",
    "write",
  ];

  const STARTUP_STAGES = [
    {
      id: "main",
      step: "01",
      fn: "main()",
      label: "Load configuration",
      detail:
        "Reads PORT, SHARDS, TTL_SCAN_INTERVAL_MS, AOF_SYNC, AOF_PATH, RDB_PATH, and RDB_INTERVAL from environment variables with validated fallbacks.",
    },
    {
      id: "store",
      step: "02",
      fn: "new_store()",
      label: "Create sharded store",
      detail:
        "Allocates cfg.shards balanced across 16,384 CRC16 hash slots and starts one background TTL expiry scanner thread per shard.",
    },
    {
      id: "rdb",
      step: "03",
      fn: "rdb_load()",
      label: "Load JSON snapshot",
      detail:
        "Loads RDB_PATH if present while skipping expired entries. Malformed snapshots are ignored without touching existing state.",
    },
    {
      id: "replay",
      step: "04",
      fn: "aof_replay()",
      label: "Replay AOF log",
      detail:
        "Applies commands recorded after the snapshot into the store while suppressing re-appends during recovery.",
    },
    {
      id: "init",
      step: "05",
      fn: "aof_init()",
      label: "Start writer & migrate",
      detail:
        "Opens or creates appendonly.aof with the v2 header, migrates legacy RESP AOF files if needed, and starts the dedicated writer thread.",
    },
    {
      id: "serve",
      step: "06",
      fn: "tcp_server()",
      label: "Snapshot & event loop",
      detail:
        "Launches the periodic RDB snapshot thread and starts serving TCP clients on the epoll/kqueue event loop. Shutdown joins and drains cleanly.",
    },
  ];

  const AOF_MODES = {
    always: {
      envValue: "AOF_SYNC=always",
      behavior:
        "Writer writes and fsyncs each batch; caller waits before the reply.",
      durability: "No acknowledged write is lost.",
      speed: "Slowest",
    },
    everysec: {
      envValue: "AOF_SYNC=everysec",
      behavior:
        "Writer writes immediately and fsyncs in the background at most once per second.",
      durability: "Up to ~1 second of writes lost on crash.",
      speed: "Balanced (default)",
    },
    no: {
      envValue: "AOF_SYNC=no",
      behavior: "Writer writes; flushing is left to the operating system.",
      durability: "OS-dependent.",
      speed: "Fastest",
    },
  };

  const ENV_VARIABLES = [
    {
      name: "PORT",
      defaultValue: "6379",
      description: "TCP port to bind (1–65535). Example .env uses 6380.",
    },
    {
      name: "SHARDS",
      defaultValue: "1",
      description:
        "Initial keyspace shards (1–1024); live resharding changes it without restart.",
    },
    {
      name: "TTL_SCAN_INTERVAL_MS",
      defaultValue: "1000",
      description:
        "Milliseconds between active TTL scanner sweeps per shard (1–86400000).",
    },
    {
      name: "AOF_SYNC",
      defaultValue: "everysec",
      description: "AOF writer fsync mode: always, everysec, or no.",
    },
    {
      name: "AOF_PATH",
      defaultValue: "data/appendonly.aof",
      description:
        "Append-only log location (one human-readable command per line).",
    },
    {
      name: "RDB_PATH",
      defaultValue: "data/dump.json",
      description: "Atomic JSON snapshot file location.",
    },
    {
      name: "RDB_INTERVAL",
      defaultValue: "60",
      description: "Seconds between background RDB snapshots (1–INT_MAX).",
    },
  ];

  const BENCHMARK_ROWS = [
    {
      mode: "standard",
      command: "SET",
      pipelineFlag: "-P 1",
      velox: 76687,
      redis: 141844,
      veloxLabel: "76,687/s",
      redisLabel: "141,844/s",
      veloxP99: "1.87 ms",
      redisP99: "1.05 ms",
      ratio: "54.1%",
      ratioNumeric: 54.1,
    },
    {
      mode: "standard",
      command: "GET",
      pipelineFlag: "-P 1",
      velox: 142045,
      redis: 164204,
      veloxLabel: "142,045/s",
      redisLabel: "164,204/s",
      veloxP99: "0.97 ms",
      redisP99: "0.74 ms",
      ratio: "86.5%",
      ratioNumeric: 86.5,
    },
    {
      mode: "pipelined",
      command: "SET",
      pipelineFlag: "-P 16",
      velox: 276243,
      redis: 869565,
      veloxLabel: "276,243/s",
      redisLabel: "869,565/s",
      veloxP99: "7.39 ms",
      redisP99: "1.19 ms",
      ratio: "31.8%",
      ratioNumeric: 31.8,
    },
    {
      mode: "pipelined",
      command: "GET",
      pipelineFlag: "-P 16",
      velox: 689655,
      redis: 1190476,
      veloxLabel: "689,655/s",
      redisLabel: "1,190,476/s",
      veloxP99: "2.10 ms",
      redisP99: "0.84 ms",
      ratio: "57.9%",
      ratioNumeric: 57.9,
    },
  ];

  const PERSISTENCE_BENCHMARK_ROWS = [
    {
      command: "SET",
      pipelineFlag: "-P 1",
      noFsync: 76687,
      everysec: 80064,
      deltaLabel: "+4.4%",
    },
    {
      command: "GET",
      pipelineFlag: "-P 1",
      noFsync: 142045,
      everysec: 146628,
      deltaLabel: "+3.2%",
    },
    {
      command: "SET",
      pipelineFlag: "-P 16",
      noFsync: 276243,
      everysec: 222717,
      deltaLabel: "-19.4%",
    },
    {
      command: "GET",
      pipelineFlag: "-P 16",
      noFsync: 689655,
      everysec: 689655,
      deltaLabel: "0.0%",
    },
  ];

  const QUICKSTART_STEPS = [
    {
      num: "01",
      title: "Clone the repo",
      copyText:
        "git clone https://github.com/0x404Arch/VeloxDB.git\ncd VeloxDB",
      lines: [
        { text: "git clone https://github.com/0x404Arch/VeloxDB.git" },
        { text: "cd VeloxDB" },
      ],
    },
    {
      num: "02",
      title: "Build & test with CMake",
      copyText:
        "cmake -S . -B build\ncmake --build build -j\nctest --test-dir build --output-on-failure",
      lines: [
        { text: "cmake -S . -B build" },
        { text: "cmake --build build -j" },
        { text: "# or: just build && just test", accent: true },
      ],
    },
    {
      num: "03",
      title: "Run & connect",
      copyText: "./build/velox",
      lines: [
        { text: "./build/velox" },
        { text: "# listening on 0.0.0.0:6379", accent: true },
        { text: "redis-cli -p 6379" },
      ],
    },
  ];

  const CLUSTER_SUBCOMMANDS = [
    { syntax: "CLUSTER KEYSLOT key", reply: "Integer hash slot in 0..16383" },
    { syntax: "CLUSTER INFO", reply: "Bulk string of cluster/sharding status" },
    {
      syntax: "CLUSTER SLOTS",
      reply: "Array of slot ranges and owning shard nodes",
    },
    { syntax: "CLUSTER SHARDS", reply: "Array of shard maps (Redis 7 format)" },
    { syntax: "CLUSTER NODES", reply: "Bulk string Redis-style nodes listing" },
    { syntax: "CLUSTER MYID", reply: "Synthetic 40-character node id" },
    {
      syntax: "CLUSTER COUNTKEYSINSLOT slot",
      reply: "Integer key count in the slot",
    },
    {
      syntax: "CLUSTER GETKEYSINSLOT slot count",
      reply: "Array of keys in the slot",
    },
    {
      syntax: "CLUSTER SETSLOT slot NODE shard",
      reply: "+OK; migrates slot and its keys to target shard",
    },
    {
      syntax: "CLUSTER RESHARD [shards]",
      reply: "+OK; rebalances all 16,384 slots (alias: REBALANCE)",
    },
  ];

  const COMMANDS = [
    {
      id: "get",
      name: "GET",
      description:
        "Retrieve the value associated with a single key. Returns null bulk string ($-1) if the key does not exist or has expired.",
      syntaxArgs: [{ text: "key", role: "key" }],
      examples: [
        { type: "cmd", cmd: "GET", key: "foo" },
        { type: "val", text: '"bar"' },
        { type: "cmd", cmd: "GET", key: "missing" },
        { type: "nil", text: "(nil)" },
      ],
      returns: "bulk string, or null bulk string ($-1) when missing",
      sampleRun: "GET user:1",
    },
    {
      id: "set",
      name: "SET",
      description:
        "Set the value of a key. Overwrites existing keys. Options such as EX, PX, NX, and XX are not implemented.",
      syntaxArgs: [
        { text: "key", role: "key" },
        { text: "value", role: "val" },
      ],
      examples: [
        { type: "cmd", cmd: "SET", key: "name", val: '"Velox"' },
        { type: "ok", text: "OK" },
        { type: "cmd", cmd: "GET", key: "name" },
        { type: "val", text: '"Velox"' },
      ],
      returns: "simple string +OK",
      sampleRun: 'SET session "abc123"',
    },
    {
      id: "del",
      name: "DEL",
      description:
        "Remove a single key from the store. Returns 1 if the key existed and was deleted, 0 otherwise.",
      syntaxArgs: [{ text: "key", role: "key" }],
      examples: [
        { type: "cmd", cmd: "DEL", key: "foo" },
        { type: "num", text: "(integer) 1" },
        { type: "cmd", cmd: "DEL", key: "missing" },
        { type: "num", text: "(integer) 0" },
      ],
      returns: "integer — 1 if deleted, 0 otherwise",
      sampleRun: "DEL session",
    },
    {
      id: "expire",
      name: "EXPIRE",
      description:
        "Set a timeout on a key in whole seconds. A negative value sets an expiry in the past, removing the key on next access.",
      syntaxArgs: [
        { text: "key", role: "key" },
        { text: "seconds", role: "val" },
      ],
      examples: [
        { type: "cmd", cmd: "SET", key: "session", val: '"abc123"' },
        { type: "ok", text: "OK" },
        { type: "cmd", cmd: "EXPIRE", key: "session", val: "3600" },
        { type: "num", text: "(integer) 1" },
      ],
      returns: "integer — 1 if the key exists, 0 otherwise",
      sampleRun: "EXPIRE user:1 120",
    },
    {
      id: "ttl",
      name: "TTL",
      description:
        "Returns the remaining time to live in seconds. Returns at least 1 for sub-second remaining TTL, -1 if no expiry is set, and -2 if missing.",
      syntaxArgs: [{ text: "key", role: "key" }],
      examples: [
        { type: "cmd", cmd: "TTL", key: "session" },
        { type: "num", text: "(integer) 3597" },
        { type: "cmd", cmd: "TTL", key: "persistent" },
        { type: "num", text: "(integer) -1" },
      ],
      returns: "TTL in seconds, -1 (no expiry), or -2 (missing key)",
      sampleRun: "TTL user:1",
    },
    {
      id: "info",
      name: "INFO",
      description:
        "Returns atomic runtime metrics as a bulk string. Sections: server, clients, memory, stats, commandstats, cluster, and keyspace (INFO or INFO all returns all).",
      syntaxArgs: [{ text: "[section]", role: "opt" }],
      examples: [
        { type: "cmd", cmd: "INFO", val: "server" },
        { type: "info", text: "redis_version:7.0.0" },
        { type: "info", text: "velox_version:1.0.0" },
        { type: "info", text: "tcp_port:6379" },
        { type: "info", text: "uptime_in_seconds:12" },
      ],
      returns: "bulk string of metrics; unknown sections return empty",
      sampleRun: "INFO server",
    },
    {
      id: "cluster",
      name: "CLUSTER",
      description:
        "Redis Cluster-style hash-slot routing using CRC16-CCITT (XMODEM) modulo 16,384 with {hash-tag} support, live slot migration, and resharding without restart.",
      syntaxArgs: [
        { text: "subcommand", role: "key" },
        { text: "[args...]", role: "opt" },
      ],
      examples: [],
      returns:
        "depends on subcommand (integer slot, array, bulk string, or +OK)",
      sampleRun: "CLUSTER KEYSLOT user:{1}",
    },
  ];

  /* ---------------- Navbar & Mobile Menu ---------------- */
  const navbar = document.getElementById("navbar");
  const menuToggle = document.getElementById("menu-toggle");
  const menuIconOpen = document.getElementById("menu-icon-open");
  const menuIconClose = document.getElementById("menu-icon-close");
  const mobileNav = document.getElementById("mobile-nav");

  function updateNavbarScroll() {
    if (navbar) navbar.classList.toggle("is-scrolled", window.scrollY > 18);
  }
  updateNavbarScroll();
  window.addEventListener("scroll", updateNavbarScroll, { passive: true });

  function setMenuOpen(open) {
    if (!menuToggle || !mobileNav || !menuIconOpen || !menuIconClose) return;
    menuToggle.setAttribute("aria-expanded", String(open));
    menuToggle.setAttribute(
      "aria-label",
      open ? "Close navigation menu" : "Open navigation menu",
    );
    mobileNav.hidden = !open;
    menuIconOpen.classList.toggle("hidden", open);
    menuIconClose.classList.toggle("hidden", !open);
  }

  if (menuToggle && mobileNav) {
    menuToggle.addEventListener("click", () => {
      setMenuOpen(mobileNav.hidden);
    });
    mobileNav.querySelectorAll("a").forEach((link) => {
      link.addEventListener("click", () => setMenuOpen(false));
    });
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") setMenuOpen(false);
    });
  }

  /* ---------------- Reveal on Scroll ---------------- */
  const revealEls = Array.from(document.querySelectorAll(".velox-reveal"));
  if (reducedMotion || !("IntersectionObserver" in window)) {
    revealEls.forEach((el) => el.classList.add("is-visible"));
  } else {
    const observer = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (entry.isIntersecting) {
            entry.target.classList.add("is-visible");
            observer.unobserve(entry.target);
          }
        });
      },
      { threshold: 0.12, rootMargin: "0px 0px -32px 0px" },
    );
    revealEls.forEach((el) => observer.observe(el));
  }

  /* ---------------- Hero Terminal ---------------- */
  const heroTerminalBody = document.getElementById("hero-terminal-body");
  const heroReplayBtn = document.getElementById("hero-replay");

  function renderHeroTerminal() {
    if (!heroTerminalBody) return;
    heroTerminalBody.innerHTML = "";
    HERO_TERMINAL_LINES.forEach((line, i) => {
      const div = document.createElement("div");
      div.className = "terminal-line velox-line";
      div.style.animationDelay = `${i * 75}ms`;

      if (line.kind === "comment") {
        const s = document.createElement("span");
        s.className = "c-dim";
        s.textContent = line.text;
        div.appendChild(s);
      } else if (line.kind === "cmd") {
        const p = document.createElement("span");
        p.className = "c-primary";
        p.textContent = "❯ ";
        const c = document.createElement("span");
        c.className = "c-warn";
        c.textContent = line.cmd;
        div.append(p, c);
        if (line.key) {
          const k = document.createElement("span");
          k.className = "c-key";
          k.textContent = " " + line.key;
          div.appendChild(k);
        }
        if (line.val) {
          const v = document.createElement("span");
          v.className = "c-val";
          v.textContent = " " + line.val;
          div.appendChild(v);
        }
      } else {
        const s = document.createElement("span");
        if (line.kind === "ok") s.className = "c-ok";
        else if (line.kind === "num") s.className = "c-primary-light";
        else s.className = "c-info-light";
        s.textContent = line.text;
        div.appendChild(s);
      }

      heroTerminalBody.appendChild(div);
    });
  }

  renderHeroTerminal();
  if (heroReplayBtn) {
    heroReplayBtn.addEventListener("click", renderHeroTerminal);
  }

  /* ---------------- Features Bento Grid ---------------- */
  const featuresGrid = document.getElementById("features-grid");
  if (featuresGrid) {
    featuresGrid.innerHTML = FEATURES.map(
      (f) => `
      <article class="feature-card ${f.wide ? "feature-wide" : ""}">
        <div>
          <div class="feature-top">
            <span class="feature-index">${f.index}.</span>
            ${FEATURE_ICONS[f.id] || ""}
          </div>
          <h3 class="feature-title">${f.title}</h3>
          <p class="feature-desc">${f.description}</p>
        </div>
        <p class="feature-foot">${f.detail}</p>
      </article>`,
    ).join("");
  }

  /* ---------------- Animated Architecture Diagram ---------------- */
  const archMount = document.getElementById("arch-diagram-mount");
  const archInspector = document.getElementById("arch-inspector");
  const archCounter = document.getElementById("arch-counter");
  const archProgress = document.getElementById("arch-progress");
  const archPlayToggle = document.getElementById("arch-play-toggle");
  const archIconPause = document.getElementById("arch-icon-pause");
  const archIconPlay = document.getElementById("arch-icon-play");
  const archPlayLabel = document.getElementById("arch-play-label");
  const archTabBtns = Array.from(document.querySelectorAll("[data-arch-tab]"));

  let archTab = "lifecycle";
  let archPlaying = !reducedMotion;
  let lifecycleIdx = 0;
  let startupIdx = 0;
  let archTimer = null;

  function arrowHtml(dir, active, scopeClass) {
    if (dir === "down") {
      return `
        <div class="edge-arrow edge-v ${scopeClass || ""} ${active ? "is-active" : ""}" aria-hidden="true">
          <svg class="edge-svg-v" viewBox="0 0 16 28" fill="none">
            <line class="edge-line" x1="8" y1="0" x2="8" y2="25" />
            <path class="edge-head" d="M4.5 21.5L8 25.5L11.5 21.5" />
          </svg>
        </div>`;
    }
    return `
      <div class="edge-arrow edge-h ${scopeClass || ""} ${active ? "is-active" : ""}" aria-hidden="true">
        <svg class="edge-svg-h" viewBox="0 0 28 16" preserveAspectRatio="none" fill="none">
          <line class="edge-line" x1="0" y1="8" x2="25" y2="8" />
          <path class="edge-head" d="M21.5 4.5L25.5 8L21.5 11.5" />
        </svg>
      </div>`;
  }

  function getFlowStage(id) {
    return FLOW_STAGES.find((s) => s.id === id) || FLOW_STAGES[0];
  }

  function renderPlayButton() {
    if (!archIconPause || !archIconPlay || !archPlayLabel) return;
    archIconPause.classList.toggle("hidden", !archPlaying);
    archIconPlay.classList.toggle("hidden", archPlaying);
    archPlayLabel.textContent = archPlaying ? "Pause" : "Auto-play";
  }

  function renderArchitecture() {
    if (!archMount || !archInspector || !archCounter || !archProgress) return;

    archTabBtns.forEach((btn) => {
      const active = btn.dataset.archTab === archTab;
      btn.classList.toggle("is-active", active);
      btn.setAttribute("aria-selected", String(active));
    });

    if (archTab === "lifecycle") {
      const activeId = FLOW_CYCLE_ORDER[lifecycleIdx];
      const activeStage = getFlowStage(activeId);
      archCounter.textContent = `${lifecycleIdx + 1} / ${FLOW_CYCLE_ORDER.length}`;

      const topRow = ["client", "poller", "parser", "dispatch", "write"]
        .map((id, i) => {
          const s = getFlowStage(id);
          const node = `
            <button type="button" data-flow-id="${id}" data-group="${s.group}" class="arch-node ${id === activeId ? "is-active" : ""}">
              <div class="arch-node-step">${s.step}</div>
              <div class="arch-node-title">${s.label}</div>
              <div class="arch-node-sub">${s.sublabel}</div>
            </button>`;
          if (i < 4) {
            const act = activeId === id;
            return (
              node +
              arrowHtml("right", act, "edge-desktop-only") +
              arrowHtml("down", act, "edge-desktop-only")
            );
          }
          return node;
        })
        .join("");

      const storeStage = getFlowStage("store");
      const persistRow = ["queue", "aof", "rdb"]
        .map((id, i) => {
          const s = getFlowStage(id);
          const node = `
            <button type="button" data-flow-id="${id}" data-group="${s.group}" class="arch-node ${id === activeId ? "is-active" : ""}">
              <div class="arch-node-step">${s.step}</div>
              <div class="arch-node-title">${s.label}</div>
              <div class="arch-node-sub">${s.sublabel}</div>
            </button>`;
          if (i < 2) {
            const act = activeId === id;
            return (
              node +
              arrowHtml("right", act, "edge-sm-only") +
              arrowHtml("down", act, "edge-sm-only")
            );
          }
          return node;
        })
        .join("");

      archMount.innerHTML = `
        <div class="arch-group">
          <div class="arch-group-label">Single-threaded event loop</div>
          <div class="arch-row-main">${topRow}</div>
        </div>
        <div class="arch-bridges-desktop">
          <div>${arrowHtml("down", activeId === "dispatch", "")}</div>
          <div>${arrowHtml("down", activeId === "store" || activeId === "queue", "")}</div>
        </div>
        <div class="arch-bridge-mobile">${arrowHtml("down", activeId === "dispatch", "")}</div>
        <div class="arch-row-bottom">
          <div class="arch-group arch-group-store">
            <div class="arch-group-label">In-memory store &amp; per-shard scanners</div>
            <button type="button" data-flow-id="store" data-group="store" class="arch-node ${activeId === "store" ? "is-active" : ""}">
              <div class="arch-node-step">${storeStage.step}</div>
              <div class="arch-node-title">${storeStage.label}</div>
              <div class="arch-node-sub">CRC16(key) % 16384 · {hash-tag} · mutex + TTL thread per shard</div>
            </button>
          </div>
          <div class="arch-group arch-group-persist">
            <div class="arch-group-label">Off-thread persistence pipeline</div>
            <div class="arch-row-persist">${persistRow}</div>
          </div>
        </div>`;

      const toneClass =
        activeStage.group === "store"
          ? "c-ok"
          : activeStage.group === "persist"
            ? "c-warn"
            : "c-primary-light";

      archInspector.innerHTML = `
        <div>
          <p class="inspector-step ${toneClass}">Step ${activeStage.step}</p>
          <h3 class="inspector-title">${activeStage.label}</h3>
          <p class="inspector-sub">${activeStage.sublabel}</p>
        </div>
        <div class="inspector-body">
          <p class="inspector-summary">${activeStage.summary}</p>
          <p class="inspector-detail">${activeStage.detail}</p>
        </div>`;

      archProgress.innerHTML = FLOW_CYCLE_ORDER.map(
        (_, i) =>
          `<div class="progress-seg ${i === lifecycleIdx ? "is-active" : ""}"></div>`,
      ).join("");

      archMount.querySelectorAll("[data-flow-id]").forEach((btn) => {
        btn.addEventListener("click", () => {
          const idx = FLOW_CYCLE_ORDER.indexOf(btn.dataset.flowId);
          if (idx !== -1) lifecycleIdx = idx;
          archPlaying = false;
          syncArchTimer();
          renderPlayButton();
          renderArchitecture();
        });
      });
    } else {
      const activeStage = STARTUP_STAGES[startupIdx];
      archCounter.textContent = `${startupIdx + 1} / ${STARTUP_STAGES.length}`;

      const row = STARTUP_STAGES.map((s, i) => {
        const node = `
          <button type="button" data-startup-idx="${i}" data-group="io" class="arch-node ${i === startupIdx ? "is-active" : ""}">
            <div class="arch-node-step">${s.step}</div>
            <div class="arch-node-fn">${s.fn}</div>
            <div class="arch-node-sub">${s.label}</div>
          </button>`;
        if (i < STARTUP_STAGES.length - 1) {
          const act = i === startupIdx;
          return (
            node +
            arrowHtml("right", act, "edge-desktop-only") +
            arrowHtml("down", act, "edge-desktop-only")
          );
        }
        return node;
      }).join("");

      archMount.innerHTML = `<div class="arch-row-startup">${row}</div>`;

      archInspector.innerHTML = `
        <div>
          <p class="inspector-step">Boot step ${activeStage.step}</p>
          <h3 class="inspector-title inspector-title-mono">${activeStage.fn}</h3>
          <p class="inspector-sub">${activeStage.label}</p>
        </div>
        <div class="inspector-body">
          <p class="inspector-detail" style="margin-top:0;color:var(--text-body)">${activeStage.detail}</p>
        </div>`;

      archProgress.innerHTML = STARTUP_STAGES.map(
        (_, i) =>
          `<div class="progress-seg ${i === startupIdx ? "is-active" : ""}"></div>`,
      ).join("");

      archMount.querySelectorAll("[data-startup-idx]").forEach((btn) => {
        btn.addEventListener("click", () => {
          startupIdx = Number(btn.dataset.startupIdx);
          archPlaying = false;
          syncArchTimer();
          renderPlayButton();
          renderArchitecture();
        });
      });
    }
  }

  function syncArchTimer() {
    if (archTimer !== null) {
      window.clearInterval(archTimer);
      archTimer = null;
    }
    if (archPlaying) {
      archTimer = window.setInterval(() => {
        if (archTab === "lifecycle") {
          lifecycleIdx = (lifecycleIdx + 1) % FLOW_CYCLE_ORDER.length;
        } else {
          startupIdx = (startupIdx + 1) % STARTUP_STAGES.length;
        }
        renderArchitecture();
      }, 2100);
    }
  }

  archTabBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      archTab = btn.dataset.archTab;
      renderArchitecture();
    });
  });

  if (archPlayToggle) {
    archPlayToggle.addEventListener("click", () => {
      archPlaying = !archPlaying;
      renderPlayButton();
      syncArchTimer();
    });
  }

  renderPlayButton();
  renderArchitecture();
  syncArchTimer();

  /* ---------------- Persistence & Sharding ---------------- */
  const persistTabBtns = Array.from(
    document.querySelectorAll("[data-persist-tab]"),
  );
  const persistAofPanel = document.getElementById("persist-panel-aof");
  const persistRdbPanel = document.getElementById("persist-panel-rdb");
  const aofModeBtns = Array.from(document.querySelectorAll("[data-aof-mode]"));
  const aofModeBox = document.getElementById("aof-mode-box");
  const envTable = document.getElementById("env-table");

  function renderAofMode(modeId) {
    const mode = AOF_MODES[modeId] || AOF_MODES.everysec;
    aofModeBtns.forEach((btn) => {
      const act = btn.dataset.aofMode === modeId;
      btn.classList.toggle("is-active", act);
      btn.setAttribute("aria-selected", String(act));
    });
    if (aofModeBox) {
      aofModeBox.innerHTML = `
        <div class="mode-box-head">
          <span class="c-primary-light">${mode.envValue}</span>
          <span style="color:#b8b2aa">${mode.speed}</span>
        </div>
        <p class="mode-box-desc">${mode.behavior}</p>
        <p class="mono" style="color:var(--text-dim)">Durability: ${mode.durability}</p>`;
    }
  }

  persistTabBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      const tab = btn.dataset.persistTab;
      persistTabBtns.forEach((b) => {
        const act = b.dataset.persistTab === tab;
        b.classList.toggle("is-active", act);
        b.setAttribute("aria-selected", String(act));
      });
      if (persistAofPanel && persistRdbPanel) {
        persistAofPanel.classList.toggle("hidden", tab !== "aof");
        persistRdbPanel.classList.toggle("hidden", tab !== "rdb");
      }
    });
  });

  aofModeBtns.forEach((btn) => {
    btn.addEventListener("click", () => renderAofMode(btn.dataset.aofMode));
  });
  renderAofMode("everysec");

  if (envTable) {
    envTable.innerHTML =
      `<div class="env-row env-head">
        <span>Variable</span>
        <span class="env-default-col">Default</span>
        <span>Description</span>
      </div>` +
      ENV_VARIABLES.map(
        (v) => `
        <div class="env-row">
          <code class="env-var">${v.name}</code>
          <code class="env-default-col">${v.defaultValue}</code>
          <div class="c-muted">
            <code class="env-default-mobile">default: ${v.defaultValue}</code>
            ${v.description}
          </div>
        </div>`,
      ).join("");
  }

  /* ---------------- Benchmarks ---------------- */
  const benchViewBtns = Array.from(
    document.querySelectorAll("[data-bench-view]"),
  );
  const benchModeTabs = document.getElementById("bench-mode-tabs");
  const benchModeBtns = Array.from(
    document.querySelectorAll("[data-bench-mode]"),
  );
  const benchViewRedis = document.getElementById("bench-view-redis");
  const benchViewPersist = document.getElementById("bench-view-persistence");
  const benchBarsCard = document.getElementById("bench-bars-card");
  const benchBarsList = document.getElementById("bench-bars-list");
  const benchTableBody = document.getElementById("bench-table-body");
  const persistBenchBody = document.getElementById("persist-bench-body");

  let benchView = "redis";
  let benchMode = "all";
  let barsReady = reducedMotion;

  function renderBenchmarks() {
    const visible =
      benchMode === "all"
        ? BENCHMARK_ROWS
        : BENCHMARK_ROWS.filter((r) => r.mode === benchMode);

    if (benchBarsList) {
      benchBarsList.innerHTML = visible
        .map(
          (row) => `
          <div>
            <div class="bar-meta">
              <span class="c-text">${row.command} <span class="c-dim">(${row.pipelineFlag})</span></span>
              <span class="c-ok tabular">${row.ratio} of Redis</span>
            </div>
            <div class="bar-row">
              <div class="bar-track">
                <div class="bar-fill bar-fill-velox" style="transform: scaleX(${barsReady ? row.ratioNumeric / 100 : 0})"></div>
              </div>
              <span class="bar-val c-text">${row.veloxLabel}</span>
            </div>
            <div class="bar-row">
              <div class="bar-track">
                <div class="bar-fill bar-fill-redis" style="transform: scaleX(${barsReady ? 1 : 0})"></div>
              </div>
              <span class="bar-val c-muted">${row.redisLabel}</span>
            </div>
          </div>`,
        )
        .join("");
    }

    if (benchTableBody) {
      benchTableBody.innerHTML = BENCHMARK_ROWS.map((row) => {
        const dimmed = benchMode !== "all" && benchMode !== row.mode;
        return `
          <tr class="${dimmed ? "is-dimmed" : ""}">
            <td><span class="c-primary-light" style="font-weight:500">${row.command}</span><span style="margin-left:8px;font-size:12px;color:var(--text-dim)">${row.pipelineFlag}</span></td>
            <td class="text-right tabular c-muted">${row.redis.toLocaleString()}</td>
            <td class="text-right tabular c-text" style="font-weight:500">${row.velox.toLocaleString()}</td>
            <td class="text-right tabular c-muted">${row.redisP99}</td>
            <td class="text-right tabular" style="color:var(--text-soft)">${row.veloxP99}</td>
          </tr>`;
      }).join("");
    }
  }

  if (persistBenchBody) {
    persistBenchBody.innerHTML = PERSISTENCE_BENCHMARK_ROWS.map(
      (row) => `
      <tr>
        <td style="padding:16px 20px"><span class="c-primary-light" style="font-weight:500">${row.command}</span><span style="margin-left:8px;font-size:12px;color:var(--text-dim)">${row.pipelineFlag}</span></td>
        <td class="text-right tabular c-muted" style="padding:16px">${row.noFsync.toLocaleString()}</td>
        <td class="text-right tabular c-text" style="padding:16px;font-weight:500">${row.everysec.toLocaleString()}</td>
        <td class="text-right tabular" style="padding:16px 20px;color:var(--text-body)">${row.deltaLabel}</td>
      </tr>`,
    ).join("");
  }

  benchViewBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      benchView = btn.dataset.benchView;
      benchViewBtns.forEach((b) => {
        const act = b.dataset.benchView === benchView;
        b.classList.toggle("is-active", act);
        b.setAttribute("aria-selected", String(act));
      });
      if (benchViewRedis)
        benchViewRedis.classList.toggle("hidden", benchView !== "redis");
      if (benchViewPersist)
        benchViewPersist.classList.toggle(
          "hidden",
          benchView !== "persistence",
        );
      if (benchModeTabs)
        benchModeTabs.classList.toggle("hidden", benchView !== "redis");
    });
  });

  benchModeBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      benchMode = btn.dataset.benchMode;
      benchModeBtns.forEach((b) => {
        const act = b.dataset.benchMode === benchMode;
        b.classList.toggle("is-active", act);
        b.setAttribute("aria-selected", String(act));
      });
      renderBenchmarks();
    });
  });

  renderBenchmarks();

  if (benchBarsCard && !barsReady && "IntersectionObserver" in window) {
    const barsObserver = new IntersectionObserver(
      (entries) => {
        if (entries.some((e) => e.isIntersecting)) {
          barsReady = true;
          renderBenchmarks();
          barsObserver.disconnect();
        }
      },
      { threshold: 0.2 },
    );
    barsObserver.observe(benchBarsCard);
  }

  /* ---------------- Quick Start Steps ---------------- */
  const quickstartGrid = document.getElementById("quickstart-grid");
  const COPY_ICON =
    '<svg class="icon-sm" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect width="14" height="14" x="8" y="8" rx="2" ry="2"/><path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2"/></svg>';
  const CHECK_ICON =
    '<svg class="icon-sm c-ok" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M20 6 9 17l-5-5"/></svg>';

  if (quickstartGrid) {
    quickstartGrid.innerHTML = QUICKSTART_STEPS.map(
      (step, idx) => `
      <div class="step-card velox-reveal is-visible" style="transition-delay:${idx * 70}ms">
        <div class="step-num">${step.num}</div>
        <h3 class="step-title">${step.title}</h3>
        <div class="step-code">
          <button type="button" data-copy-idx="${idx}" class="copy-btn" aria-label="Copy ${step.title} commands">
            ${COPY_ICON}
          </button>
          ${step.lines
            .map(
              (l) =>
                `<div class="${l.accent ? "c-primary-light" : ""}"${l.accent ? ' style="margin-top:4px"' : ""}>${l.text}</div>`,
            )
            .join("")}
        </div>
      </div>`,
    ).join("");

    quickstartGrid.querySelectorAll("[data-copy-idx]").forEach((btn) => {
      btn.addEventListener("click", async () => {
        const text = QUICKSTART_STEPS[Number(btn.dataset.copyIdx)].copyText;
        try {
          await navigator.clipboard.writeText(text);
        } catch {
          const ta = document.createElement("textarea");
          ta.value = text;
          ta.style.position = "fixed";
          ta.style.opacity = "0";
          document.body.appendChild(ta);
          ta.select();
          document.execCommand("copy");
          document.body.removeChild(ta);
        }
        btn.innerHTML = CHECK_ICON;
        window.setTimeout(() => {
          btn.innerHTML = COPY_ICON;
        }, 1600);
      });
    });
  }

  /* ---------------- Command Reference & Interactive CLI ---------------- */
  const cmdTabs = document.getElementById("cmd-tabs");
  const cmdSpecCard = document.getElementById("cmd-spec-card");
  const cliHistoryEl = document.getElementById("cli-history");
  const cliForm = document.getElementById("cli-form");
  const cliInput = document.getElementById("velox-cli-input");

  let activeCmd = "get";
  const startTime = Date.now();
  let shards = 1;
  let epoch = 1;
  const store = new Map([["user:1", { value: "john doe", expiresAtMs: null }]]);
  const stats = {
    total: 1,
    counts: { GET: 0, SET: 1, DEL: 0, EXPIRE: 0, TTL: 0, INFO: 0, CLUSTER: 0 },
  };
  let history = [
    {
      kind: "info",
      text: "# Try GET, SET, DEL, EXPIRE, TTL, INFO, or CLUSTER KEYSLOT",
    },
    { kind: "input", text: 'SET user:1 "john doe"' },
    { kind: "ok", text: "OK" },
  ];

  function crc16Slot(key) {
    let target = key;
    const open = key.indexOf("{");
    if (open !== -1) {
      const close = key.indexOf("}", open + 1);
      if (close !== -1 && close > open + 1) target = key.slice(open + 1, close);
    }
    let crc = 0;
    for (let i = 0; i < target.length; i += 1) {
      crc ^= target.charCodeAt(i) << 8;
      for (let j = 0; j < 8; j += 1) {
        if ((crc & 0x8000) !== 0) crc = ((crc << 1) ^ 0x1021) & 0xffff;
        else crc = (crc << 1) & 0xffff;
      }
    }
    return crc % 16384;
  }

  function tokenizeCommand(raw) {
    const tokens = [];
    const regex = /"([^"]*)"|'([^']*)'|(\S+)/g;
    let match = regex.exec(raw);
    while (match !== null) {
      tokens.push(match[1] ?? match[2] ?? match[3] ?? "");
      match = regex.exec(raw);
    }
    return tokens;
  }

  function pruneExpired(key) {
    const entry = store.get(key);
    if (!entry) return undefined;
    if (entry.expiresAtMs !== null && Date.now() >= entry.expiresAtMs) {
      store.delete(key);
      return undefined;
    }
    return entry;
  }

  function renderCliHistory() {
    if (!cliHistoryEl) return;
    cliHistoryEl.innerHTML = "";
    history.forEach((entry) => {
      const div = document.createElement("div");
      div.className = "cli-line";
      if (entry.kind === "input") {
        const prompt = document.createElement("span");
        prompt.className = "c-primary";
        prompt.textContent = "❯ ";
        const cmdText = document.createElement("span");
        cmdText.className = "c-text";
        cmdText.textContent = entry.text;
        div.append(prompt, cmdText);
      } else {
        const s = document.createElement("span");
        if (entry.kind === "ok") s.className = "c-ok";
        else if (entry.kind === "val") s.className = "c-val";
        else if (entry.kind === "num") s.className = "c-primary-light";
        else if (entry.kind === "nil") s.className = "c-dim";
        else if (entry.kind === "err") s.className = "c-err";
        else s.className = "c-info";
        s.textContent = entry.text;
        div.appendChild(s);
      }
      cliHistoryEl.appendChild(div);
    });
    cliHistoryEl.scrollTop = cliHistoryEl.scrollHeight;
  }

  function executeCommand(raw) {
    const trimmed = raw.trim();
    if (!trimmed) return;
    const tokens = tokenizeCommand(trimmed);
    const cmd = (tokens[0] || "").toUpperCase();
    const args = tokens.slice(1);
    const lines = [{ kind: "input", text: trimmed }];
    const push = (kind, text) => lines.push({ kind, text });

    if (cmd === "SET") {
      if (args.length !== 2) {
        push(
          "err",
          args.length > 2
            ? "(error) SET options (EX, PX, NX, XX) are not implemented; syntax: SET key value"
            : "(error) wrong number of arguments for SET",
        );
      } else {
        store.set(args[0], { value: args[1], expiresAtMs: null });
        stats.total += 1;
        stats.counts.SET += 1;
        push("ok", "OK");
      }
    } else if (cmd === "GET") {
      if (args.length !== 1)
        push("err", "(error) wrong number of arguments for GET");
      else {
        stats.total += 1;
        stats.counts.GET += 1;
        const entry = pruneExpired(args[0]);
        if (!entry) push("nil", "(nil)");
        else push("val", `"${entry.value}"`);
      }
    } else if (cmd === "DEL") {
      if (args.length !== 1)
        push("err", "(error) wrong number of arguments for DEL");
      else {
        stats.total += 1;
        stats.counts.DEL += 1;
        const entry = pruneExpired(args[0]);
        if (entry) {
          store.delete(args[0]);
          push("num", "(integer) 1");
        } else {
          push("num", "(integer) 0");
        }
      }
    } else if (cmd === "EXPIRE") {
      if (args.length !== 2)
        push("err", "(error) wrong number of arguments for EXPIRE");
      else {
        const secs = Number(args[1]);
        if (!Number.isInteger(secs))
          push("err", "(error) value is not an integer");
        else {
          stats.total += 1;
          stats.counts.EXPIRE += 1;
          const entry = pruneExpired(args[0]);
          if (!entry) push("num", "(integer) 0");
          else {
            entry.expiresAtMs = Date.now() + secs * 1000;
            store.set(args[0], entry);
            push("num", "(integer) 1");
          }
        }
      }
    } else if (cmd === "TTL") {
      if (args.length !== 1)
        push("err", "(error) wrong number of arguments for TTL");
      else {
        stats.total += 1;
        stats.counts.TTL += 1;
        const entry = pruneExpired(args[0]);
        if (!entry) push("num", "(integer) -2");
        else if (entry.expiresAtMs === null) push("num", "(integer) -1");
        else
          push(
            "num",
            `(integer) ${Math.max(1, Math.ceil((entry.expiresAtMs - Date.now()) / 1000))}`,
          );
      }
    } else if (cmd === "CLUSTER") {
      const sub = (args[0] || "").toUpperCase();
      stats.total += 1;
      stats.counts.CLUSTER += 1;
      if (sub === "KEYSLOT" && args[1]) {
        push("num", `(integer) ${crc16Slot(args[1])}`);
      } else if (sub === "INFO") {
        push("info", "cluster_state:ok");
        push("info", "cluster_slots_assigned:16384");
        push("info", `cluster_current_epoch:${epoch}`);
        push("info", `cluster_size:${shards}`);
      } else if (sub === "COUNTKEYSINSLOT" && args[1]) {
        const slot = Number(args[1]);
        if (!Number.isInteger(slot) || slot < 0 || slot >= 16384) {
          push("err", "(error) slot must be between 0 and 16383");
        } else {
          let count = 0;
          for (const k of store.keys()) {
            if (pruneExpired(k) && crc16Slot(k) === slot) count += 1;
          }
          push("num", `(integer) ${count}`);
        }
      } else if (sub === "RESHARD" || sub === "REBALANCE") {
        const target = args[1] ? Number(args[1]) : shards;
        if (!Number.isInteger(target) || target < 1 || target > 1024) {
          push("err", "(error) shard count must be 1..1024");
        } else {
          shards = target;
          epoch += 1;
          push("ok", "OK");
        }
      } else {
        push(
          "err",
          "(error) try: CLUSTER KEYSLOT <key> | CLUSTER INFO | CLUSTER COUNTKEYSINSLOT <slot> | CLUSTER RESHARD [n]",
        );
      }
    } else if (cmd === "INFO") {
      stats.total += 1;
      stats.counts.INFO += 1;
      const section = (args[0] || "").toLowerCase();
      const uptime = Math.floor((Date.now() - startTime) / 1000);
      const keys = Array.from(store.keys()).filter(
        (k) => pruneExpired(k) !== undefined,
      );
      const expiring = keys.filter(
        (k) => store.get(k) && store.get(k).expiresAtMs !== null,
      ).length;

      const sections = {
        server: [
          "redis_version:7.0.0",
          "velox_version:1.0.0",
          "tcp_port:6379",
          `uptime_in_seconds:${uptime}`,
        ],
        clients: ["connected_clients:1"],
        memory: [`keys_stored:${keys.length}`],
        stats: [
          `total_commands_processed:${stats.total}`,
          "instantaneous_ops_per_sec:0",
        ],
        commandstats: Object.entries(stats.counts).map(
          ([k, v]) => `cmdstat_${k.toLowerCase()}:calls=${v}`,
        ),
        cluster: [
          "cluster_enabled:1",
          `cluster_shards:${shards}`,
          `cluster_epoch:${epoch}`,
        ],
        keyspace: [`db0:keys=${keys.length},expires=${expiring}`],
      };

      if (!section || section === "all") {
        Object.entries(sections).forEach(([name, vals]) => {
          push("info", `# ${name}`);
          vals.forEach((v) => push("info", v));
        });
      } else if (sections[section]) {
        sections[section].forEach((v) => push("info", v));
      } else {
        push("nil", "(empty bulk string)");
      }
    } else {
      push(
        "err",
        `(error) unknown command '${cmd}' — try GET, SET, DEL, EXPIRE, TTL, INFO, or CLUSTER`,
      );
    }

    history = history.concat(lines).slice(-14);
    renderCliHistory();
  }

  function renderCommands() {
    if (cmdTabs) {
      cmdTabs.innerHTML = COMMANDS.map(
        (cmd) => `
        <button
          type="button"
          role="tab"
          aria-selected="${cmd.id === activeCmd}"
          data-cmd-id="${cmd.id}"
          class="tab-btn ${cmd.id === activeCmd ? "is-active" : ""}"
        >${cmd.name}</button>`,
      ).join("");
      cmdTabs.querySelectorAll("[data-cmd-id]").forEach((btn) => {
        btn.addEventListener("click", () => {
          activeCmd = btn.dataset.cmdId;
          renderCommands();
        });
      });
    }

    const spec = COMMANDS.find((c) => c.id === activeCmd) || COMMANDS[0];
    if (cmdSpecCard) {
      let bodyHtml = "";
      if (spec.id === "cluster") {
        bodyHtml = `<div class="cluster-list">
          ${CLUSTER_SUBCOMMANDS.map(
            (sub) => `
            <div class="cluster-item">
              <div class="c-primary-light">${sub.syntax}</div>
              <div style="margin-top:2px;color:#9a948c">${sub.reply}</div>
            </div>`,
          ).join("")}
        </div>`;
      } else {
        const argsHtml = spec.syntaxArgs
          .map((arg) => {
            const cls =
              arg.role === "key" ? "c-key" : arg.role === "val" ? "c-val" : "";
            return `<span class="${cls}" style="margin-left:8px;${arg.role === "opt" ? "color:#b8b2aa" : ""}">${arg.text}</span>`;
          })
          .join("");

        const exHtml = spec.examples
          .map((line) => {
            if (line.type === "cmd") {
              return `<div class="terminal-line"><span class="c-primary">❯ </span><span class="c-warn">${line.cmd}</span>${line.key ? `<span class="c-key"> ${line.key}</span>` : ""}${line.val ? `<span class="c-val"> ${line.val}</span>` : ""}</div>`;
            }
            const cls =
              line.type === "val"
                ? "c-val"
                : line.type === "ok"
                  ? "c-ok"
                  : line.type === "num"
                    ? "c-primary-light"
                    : line.type === "nil"
                      ? "c-dim"
                      : "c-info-light";
            return `<div class="terminal-line"><span class="${cls}">${line.text}</span></div>`;
          })
          .join("");

        bodyHtml = `
          <div class="cmd-syntax">
            <span class="cmd-syntax-label">Syntax</span>
            <span class="c-primary-light">${spec.name}</span>${argsHtml}
          </div>
          <div class="cmd-examples">${exHtml}</div>`;
      }

      cmdSpecCard.innerHTML = `
        <div class="cmd-spec-head">
          <h4 class="cmd-spec-name">${spec.name}</h4>
          <button type="button" id="run-sample-btn" class="run-sample-btn">
            <svg class="icon-xs c-primary-light" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <polygon points="6 3 20 12 6 21 6 3" />
            </svg>
            Run sample
          </button>
        </div>
        <p class="panel-copy" style="margin-top:12px">${spec.description}</p>
        ${bodyHtml}
        <p class="cmd-returns">Returns: ${spec.returns}</p>`;

      const runBtn = document.getElementById("run-sample-btn");
      if (runBtn)
        runBtn.addEventListener("click", () => executeCommand(spec.sampleRun));
    }
  }

  renderCommands();
  renderCliHistory();

  if (cliForm && cliInput) {
    cliForm.addEventListener("submit", (e) => {
      e.preventDefault();
      executeCommand(cliInput.value);
      cliInput.value = "";
    });
  }

  /* ---------------- Footer Command Jump Links ---------------- */
  document.querySelectorAll("[data-jump-cmd]").forEach((btn) => {
    btn.addEventListener("click", () => {
      activeCmd = btn.dataset.jumpCmd;
      renderCommands();
      const target = document.getElementById("commands");
      if (target) target.scrollIntoView({ behavior: "smooth", block: "start" });
    });
  });
})();
