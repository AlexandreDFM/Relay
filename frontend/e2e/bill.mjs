#!/usr/bin/env node
// Bill, the other side of the mobile end-to-end tests.
//
// Logs in as Bill (demo seed) on the Relay server, replies to the phone's first
// message, and records the events he receives. On SIGTERM or SIGINT he checks
// that the phone's message, its edit and its deletion all reached him in real
// time, and exits with 1 when one is missing.
//
//   RELAY_URL=ws://127.0.0.1:8080 node e2e/bill.mjs
const url = process.env.RELAY_URL ?? "ws://127.0.0.1:8080";
// The phone may lose the last character it types (see flows/chat.yaml): match the start only.
const MESSAGE = "Hi from mobil";
const EDITED = "Hi from mobile (edited";
const REPLY = "Reply from Bill";

const seen = { created: false, updated: false, deleted: false };
let phoneMessageId = null;
let next = 1;

const ws = new WebSocket(url);
const send = (type, payload) => ws.send(JSON.stringify({ id: String(next++), type, payload }));

ws.addEventListener("open", () => send("auth.login", { name: "Bill", password: "pass" }));
ws.addEventListener("error", () => {
    console.error(`bill: cannot reach ${url}`);
    process.exit(1);
});
ws.addEventListener("message", ({ data }) => {
    const frame = JSON.parse(String(data));
    if (frame.id === "1") {
        if (!frame.ok) {
            console.error(`bill: login failed: ${JSON.stringify(frame.error)}`);
            process.exit(1);
        }
        console.log("bill: signed in, waiting for the phone");
        return;
    }
    if (!frame.event) return;
    const message = frame.data.message;
    if (frame.event === "message.created" && message.content.startsWith(MESSAGE)) {
        seen.created = true;
        phoneMessageId = message.id;
        console.log("bill: received the phone's message, replying");
        send("message.send", { channelId: message.channelId, content: REPLY });
    } else if (frame.event === "message.updated" && message.content.startsWith(EDITED)) {
        seen.updated = true;
        console.log("bill: received the edit");
    } else if (frame.event === "message.deleted" && frame.data.messageId === phoneMessageId) {
        seen.deleted = true;
        console.log("bill: received the deletion");
    }
});

function finish() {
    const missing = Object.entries(seen)
        .filter(([, ok]) => !ok)
        .map(([name]) => `message.${name}`);
    if (missing.length) console.error(`bill: never received ${missing.join(", ")}`);
    else console.log("bill: every change made on the phone reached him in real time");
    ws.close();
    process.exit(missing.length ? 1 : 0);
}
process.on("SIGTERM", finish);
process.on("SIGINT", finish);
