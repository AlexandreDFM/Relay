#!/usr/bin/env node
// End-to-end check of a running Relay server (Node >= 22, no dependency).
//
//   RELAY_URL=ws://127.0.0.1:8080 node scripts/smoke-test.mjs [--fuzz-seconds 10]
//
// Expects a server started on the demo seed (backend/seed).

const url = process.env.RELAY_URL ?? "ws://127.0.0.1:8080";
const fuzzIndex = process.argv.indexOf("--fuzz-seconds");
const fuzzSeconds = fuzzIndex > 0 ? Number(process.argv[fuzzIndex + 1]) : 3;

let failures = 0;
function check(condition, label) {
    if (condition) {
        console.log(`  ok   ${label}`);
    } else {
        failures++;
        console.error(`  FAIL ${label}`);
    }
}

/** Minimal client: replies arrive in request order, events start with "600 ". */
class Client {
    constructor(name) {
        this.name = name;
        this.pending = [];
        this.events = [];
        this.waiters = [];
    }

    connect() {
        return new Promise((resolve, reject) => {
            this.ws = new WebSocket(url);
            this.ws.addEventListener("open", () => resolve(this));
            this.ws.addEventListener("error", (e) => reject(new Error(`${this.name}: ${e.message ?? "error"}`)));
            this.ws.addEventListener("message", ({ data }) => this.onFrame(String(data)));
        });
    }

    onFrame(frame) {
        const space = frame.indexOf(" ");
        const status = Number(frame.slice(0, space));
        const body = JSON.parse(frame.slice(space + 1));
        if (status === 600) {
            this.events.push(body);
            this.waiters = this.waiters.filter((w) => !w(body));
            return;
        }
        const next = this.pending.shift();
        if (next) next({ status, body });
    }

    request(...parts) {
        return new Promise((resolve) => {
            this.pending.push(resolve);
            this.ws.send(parts.join("\r"));
        });
    }

    waitEvent(predicate, timeoutMs = 2000) {
        const existing = this.events.find(predicate);
        if (existing) return Promise.resolve(existing);
        return new Promise((resolve) => {
            const timer = setTimeout(() => resolve(null), timeoutMs);
            this.waiters.push((event) => {
                if (!predicate(event)) return false;
                clearTimeout(timer);
                resolve(event);
                return true;
            });
        });
    }

    close() {
        this.ws.close();
    }
}

async function main() {
    console.log(`Relay smoke test against ${url}`);

    const bob = await new Client("bob").connect();
    const bill = await new Client("bill").connect();

    check((await bob.request(5)).status === 401, "anonymous request is rejected with 401");
    check((await bob.request(0, "Bob", "wrong")).status === 401, "wrong password is rejected");
    const login = await bob.request(0, "Bob", "pass");
    check(login.status === 200 && login.body.user.id === 0, "Bob logs in");
    check((await bill.request(0, "Bill", "pass")).status === 200, "Bill logs in");
    check((await bob.waitEvent((e) => e.event === "user.online" && e.userId === 1)) !== null, "Bob sees Bill online");

    const servers = await bob.request(5);
    check(servers.status === 200 && servers.body.servers.length === 3, "Bob lists his 3 servers");
    const chats = await bob.request(4);
    check(chats.status === 200 && chats.body.chats.length === 4, "Bob lists his 4 chats");

    const content = "Hello - with / separators, \"quotes\" and é😀";
    const sent = await bob.request(3, 0, 0, content);
    check(sent.status === 200 && sent.body.message.content === content, "message is sent verbatim");
    const created = await bill.waitEvent((e) => e.event === "message.created" && e.message.id === sent.body.message.id);
    check(created?.message.content === content, "Bill receives the full message in real time");

    const edited = await bob.request(6, 0, 0, sent.body.message.id, "edited");
    check(edited.status === 200 && edited.body.message.editedAt !== null, "Bob edits his message");
    check((await bill.request(6, 0, 0, sent.body.message.id, "hack")).status === 403, "Bill cannot edit it");
    check(
        (await bill.waitEvent((e) => e.event === "message.updated")) !== null,
        "Bill receives the edit event",
    );

    const history = await bill.request(7, 0, 0, 50);
    check(history.body.messages.at(-1)?.content === "edited", "history returns the edited message last");

    // Former use-after-free: a client vanishes, then a broadcast targets it.
    bill.ws.close();
    await new Promise((r) => setTimeout(r, 200));
    check((await bob.request(3, 0, 0, "after Bill left")).status === 200, "broadcast after a disconnect is safe");

    for (const frame of ["", "3", "3\r0", "11\rx\ry", "9\r-1", "\r\r\r", "7\r0\r0\r-5"]) {
        const reply = await bob.request(frame);
        check(reply.status === 400, `malformed ${JSON.stringify(frame)} -> 400`);
    }

    // Fuzz: random frames from a fresh client, the server must keep answering.
    const fuzzer = await new Client("fuzzer").connect();
    await fuzzer.request(0, "Bull", "pass");
    const deadline = Date.now() + fuzzSeconds * 1000;
    let sentFrames = 0;
    while (Date.now() < deadline) {
        const opcode = Math.floor(Math.random() * 18) - 1;
        const args = Array.from({ length: Math.floor(Math.random() * 5) }, () =>
            Math.random() < 0.5 ? String(Math.floor(Math.random() * 10) - 2) : Math.random().toString(36).slice(2),
        );
        await fuzzer.request(opcode, ...args);
        sentFrames++;
    }
    check((await bob.request(5)).status === 200, `server still answers after ${sentFrames} fuzz frames`);

    fuzzer.close();
    bob.close();
    console.log(failures === 0 ? "All checks passed" : `${failures} check(s) failed`);
    process.exit(failures === 0 ? 0 : 1);
}

main().catch((error) => {
    console.error(error);
    process.exit(1);
});
