#!/usr/bin/env node
// Load test: many connected users in one channel, a steady flow of messages, and the time each
// message takes to reach every member. Optionally samples the server's memory and CPU.
//
//   RELAY_TRUST_PROXY=1 ./build/release/relay_socket_server &
//   node scripts/bench.mjs --clients 200 --rate 50 --seconds 30 --pid $!
//
// Each simulated user connects with its own X-Forwarded-For address, so the server must trust it
// (RELAY_TRUST_PROXY=1) or the login rate limit stops the setup. Use a throwaway data folder:
// the script creates users and a server. Node 22 or later.

import { execFileSync } from "node:child_process";
import { parseArgs } from "node:util";

const { values: args } = parseArgs({
    options: {
        url: { type: "string", default: process.env.RELAY_URL ?? "ws://127.0.0.1:8080" },
        clients: { type: "string", default: "200" },
        rate: { type: "string", default: "50" },
        seconds: { type: "string", default: "30" },
        pid: { type: "string" },
    },
});
const clients = Number(args.clients);
const rate = Number(args.rate);
const seconds = Number(args.seconds);
const pid = args.pid ? Number(args.pid) : null;
const run = Date.now().toString(36);
const password = "bench password";

class Client {
    constructor(index) {
        this.index = index;
        this.nextId = 1;
        this.pending = new Map();
        this.onEvent = () => {};
    }

    connect() {
        // One address per user: each one has its own login rate limit.
        const address = `10.${(this.index >> 16) & 255}.${(this.index >> 8) & 255}.${this.index & 255}`;
        this.ws = new WebSocket(args.url, { headers: { "X-Forwarded-For": address } });
        this.ws.onmessage = (message) => {
            const frame = JSON.parse(message.data);
            if (frame.event) return this.onEvent(frame);
            const resolve = this.pending.get(frame.id);
            this.pending.delete(frame.id);
            resolve?.(frame);
        };
        return new Promise((resolve, reject) => {
            this.ws.onopen = resolve;
            this.ws.onerror = () => reject(new Error(`client ${this.index} cannot connect to ${args.url}`));
        });
    }

    async request(type, payload = {}) {
        const id = String(this.nextId++);
        const reply = await new Promise((resolve) => {
            this.pending.set(id, resolve);
            this.ws.send(JSON.stringify({ id, type, payload }));
        });
        if (!reply.ok) throw new Error(`${type}: ${reply.error.code} ${reply.error.message}`);
        return reply.data;
    }

    async signIn(name) {
        await this.request("auth.register", { name, password });
        return (await this.request("auth.login", { name, password })).user;
    }
}

/** Resident memory (MiB) and CPU (% of one core) of a process, from ps. */
function sample(processId) {
    try {
        const [rss, cpu] = execFileSync("ps", ["-o", "rss=,%cpu=", "-p", String(processId)], { encoding: "utf8" })
            .trim()
            .split(/\s+/)
            .map(Number);
        return { rssMiB: rss / 1024, cpu };
    } catch {
        return null;
    }
}

function percentile(sorted, p) {
    if (!sorted.length) return NaN;
    return sorted[Math.min(sorted.length - 1, Math.floor((p / 100) * sorted.length))];
}

async function inBatches(items, size, task) {
    for (let i = 0; i < items.length; i += size) await Promise.all(items.slice(i, i + size).map(task));
}

async function main() {
    const before = pid ? sample(pid) : null;

    // ---- Setup: users, one server, everyone in its general channel ----
    const setupStart = performance.now();
    const all = Array.from({ length: clients }, (_, i) => new Client(i));
    await inBatches(all, 50, (client) => client.connect());
    const owner = all[0];
    await owner.signIn(`bench-${run}-0`);
    const { server, channels } = await owner.request("server.create", { name: `bench ${run}` });
    const channelId = channels[0].id;
    const { invite } = await owner.request("invite.create", { serverId: server.id, maxUses: 1000 });
    await inBatches(all.slice(1), 25, async (client) => {
        client.user = await client.signIn(`bench-${run}-${client.index}`);
        await client.request("invite.accept", { code: invite.code });
    });
    const setupSeconds = (performance.now() - setupStart) / 1000;
    const idle = pid ? sample(pid) : null;

    // ---- Load: random senders, every member records when each message arrives ----
    const sentAt = new Map();
    const delivery = [];
    const replies = [];
    let received = 0;
    for (const client of all)
        client.onEvent = (frame) => {
            if (frame.event !== "message.created") return;
            const start = sentAt.get(frame.data.message.content);
            if (start === undefined) return;
            delivery.push(performance.now() - start);
            received++;
        };

    const samples = [];
    const sampler = pid ? setInterval(() => samples.push(sample(pid)), 1000) : null;
    const total = Math.round(rate * seconds);
    const loadStart = performance.now();
    const sends = [];
    for (let i = 0; i < total; i++) {
        const due = loadStart + (i * 1000) / rate;
        const wait = due - performance.now();
        if (wait > 0) await new Promise((resolve) => setTimeout(resolve, wait));
        const sender = all[Math.floor(Math.random() * clients)];
        const content = `load ${run} ${i}`;
        const start = performance.now();
        sentAt.set(content, start);
        sends.push(
            sender
                .request("message.send", { channelId, content })
                .then(() => replies.push(performance.now() - start)),
        );
    }
    await Promise.all(sends);
    // Let the last events arrive.
    // Every member but the sender, whose own connection gets the reply instead.
    const expected = total * (clients - 1);
    const deadline = performance.now() + 5000;
    while (received < expected && performance.now() < deadline) await new Promise((r) => setTimeout(r, 50));
    const loadSeconds = (performance.now() - loadStart) / 1000;
    if (sampler) clearInterval(sampler);

    for (const client of all) client.ws.close();

    // ---- Report ----
    delivery.sort((a, b) => a - b);
    replies.sort((a, b) => a - b);
    const ms = (value) => `${value.toFixed(1)} ms`;
    const valid = samples.filter(Boolean);
    const peak = valid.reduce((max, s) => Math.max(max, s.rssMiB), 0);
    const cpu = valid.length ? valid.reduce((sum, s) => sum + s.cpu, 0) / valid.length : NaN;

    console.log(`## Relay load test (${new Date().toISOString()})\n`);
    console.log(`| Setting | Value |\n|---|---|`);
    console.log(`| Connected users, all in one channel | ${clients} |`);
    console.log(`| Messages sent | ${total} (${rate}/s for ${seconds} s) |`);
    console.log(`| Events delivered | ${received} of ${expected} (${loadSeconds.toFixed(1)} s) |`);
    console.log(`| Setup (register, log in, join) | ${setupSeconds.toFixed(1)} s |\n`);
    console.log(`| Latency | p50 | p95 | p99 | max |\n|---|---|---|---|---|`);
    console.log(
        `| Reply to the sender | ${ms(percentile(replies, 50))} | ${ms(percentile(replies, 95))} | ${ms(percentile(replies, 99))} | ${ms(replies.at(-1) ?? NaN)} |`,
    );
    console.log(
        `| Event to every member | ${ms(percentile(delivery, 50))} | ${ms(percentile(delivery, 95))} | ${ms(percentile(delivery, 99))} | ${ms(delivery.at(-1) ?? NaN)} |`,
    );
    if (pid) {
        console.log(`\n| Server process | Value |\n|---|---|`);
        if (before) console.log(`| Memory before the test | ${before.rssMiB.toFixed(1)} MiB |`);
        if (idle) console.log(`| Memory with ${clients} users connected | ${idle.rssMiB.toFixed(1)} MiB |`);
        console.log(`| Peak memory under load | ${peak.toFixed(1)} MiB |`);
        console.log(`| Average CPU under load | ${cpu.toFixed(1)} % of one core |`);
    }
    if (received < expected) process.exitCode = 1;
}

main().catch((error) => {
    console.error(error.message);
    process.exit(1);
});
