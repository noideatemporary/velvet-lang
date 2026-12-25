// 8-Worker Node.js cluster HTTP/1.1 TechEmpower Baseline
// Implements /plaintext and dynamic JSON.stringify /json with built-in RFC 7231 Date header.
// Usage: node baseline_node.mjs <port>

import cluster from "node:cluster";
import http from "node:http";

const PORT = Number(process.argv[2] || 8942);
const WORKERS = 8;

if (cluster.isPrimary) {
  for (let i = 0; i < WORKERS; i++) {
    cluster.fork();
  }
  const shutdown = () => {
    for (const id of Object.keys(cluster.workers)) {
      try { cluster.workers[id].process.kill("SIGTERM"); } catch {}
    }
    process.exit(0);
  };
  process.on("SIGTERM", shutdown);
  process.on("SIGINT", shutdown);
} else {
  const PT_BODY = Buffer.from("Hello, World!");
  const server = http.createServer((req, res) => {
    if (req.url === "/plaintext") {
      res.writeHead(200, {
        "Content-Type": "text/plain",
        "Server": "nodejs",
        "Content-Length": PT_BODY.length,
      });
      res.end(PT_BODY);
    } else if (req.url === "/json") {
      const body = JSON.stringify({ message: "Hello, World!" });
      res.writeHead(200, {
        "Content-Type": "application/json",
        "Server": "nodejs",
        "Content-Length": Buffer.byteLength(body),
      });
      res.end(body);
    } else {
      const body = JSON.stringify({ ok: false, error: "not_found" });
      res.writeHead(404, {
        "Content-Type": "application/json",
        "Server": "nodejs",
        "Content-Length": Buffer.byteLength(body),
      });
      res.end(body);
    }
  });
  server.keepAliveTimeout = 60000;
  server.headersTimeout = 65000;
  server.maxRequestsPerSocket = 0;
  server.listen(PORT, "127.0.0.1");
}
