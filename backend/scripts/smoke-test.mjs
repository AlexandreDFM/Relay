#!/usr/bin/env node
// End-to-end check of a running Relay server, protocol v2 (Node >= 22, no dependency).
//
//   RELAY_URL=ws://127.0.0.1:8080 node scripts/smoke-test.mjs [--fuzz-seconds 10]
//
// Expects a server started on the demo seed (backend/seed). Authentication attempts are rate
// limited by client address: wait a minute before running it twice against the same server.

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

/** Minimal client: replies are matched by request id, events have an "event" field. */
class Client {
    constructor(name) {
        this.name = name;
        this.nextId = 1;
        this.pending = new Map();
        this.orphans = [];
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
        const message = JSON.parse(frame);
        if (message.event) {
            this.events.push(message);
            this.waiters = this.waiters.filter((w) => !w(message));
            return;
        }
        const resolve = this.pending.get(message.id);
        if (resolve) {
            this.pending.delete(message.id);
            resolve(message);
        } else {
            this.orphans.push(message);
        }
    }

    /** Sends a request and resolves with the reply ({ok, data} or {ok: false, error}). */
    request(type, payload = {}) {
        const id = `${this.name}-${this.nextId++}`;
        return this.raw(JSON.stringify({ id, type, payload }), id);
    }

    /** Sends any frame; resolves with the reply to `id` (or the next id-less reply). */
    raw(frame, id = null) {
        return new Promise((resolve) => {
            if (id !== null) this.pending.set(id, resolve);
            else this.pending.set(null, resolve);
            this.ws.send(frame);
        });
    }

    waitEvent(predicate, timeoutMs = 2000) {
        const found = this.events.find(predicate);
        if (found) return Promise.resolve(found);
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

const code = (reply) => (reply.ok ? "OK" : reply.error?.code);

async function main() {
    console.log(`Relay smoke test against ${url}`);

    const bob = await new Client("bob").connect();
    const bill = await new Client("bill").connect();

    // ---- Authentication ----
    check(code(await bob.request("server.list")) === "UNAUTHORIZED", "requests need a session");

    const bobLogin = await bob.request("auth.login", { name: "Bob", password: "pass", device: "smoke test" });
    check(bobLogin.ok && typeof bobLogin.data.token === "string" && bobLogin.data.token.length >= 40, "Bob logs in");
    check(code(await bill.request("auth.login", { name: "Bill", password: "wrong" })) === "UNAUTHORIZED", "wrong password");
    const billLogin = await bill.request("auth.login", { name: "Bill", password: "pass" });
    check(billLogin.ok, "Bill logs in");
    check(
        (await bob.waitEvent((e) => e.event === "presence.updated" && e.data.userId === 1 && e.data.online)) !== null,
        "Bob sees Bill come online",
    );

    const users = await bob.request("user.list");
    check(users.ok && users.data.users.find((u) => u.id === 1)?.online === true, "user list shows presence");

    // Profile: the change reaches the others; the picture must be an image data URL.
    const avatar = "data:image/png;base64,iVBORw0KGgo=";
    const profile = await bob.request("user.update", { displayName: "Bob M.", avatar, statusText: "Testing" });
    check(profile.ok && profile.data.user.displayName === "Bob M." && profile.data.user.avatar === avatar, "Bob changes his profile");
    const updated = await bill.waitEvent((e) => e.event === "user.updated" && e.data.user.name === "Bob");
    check(updated?.data.user.statusText === "Testing", "Bill sees Bob's new profile");
    check(code(await bob.request("user.update", { avatar: "https://example.com/x.png" })) === "BAD_REQUEST", "a picture must be a data URL");

    // A new connection resumes the session with the token, without the password.
    const bobPhone = await new Client("bob-phone").connect();
    const resumed = await bobPhone.request("auth.resume", { token: bobLogin.data.token });
    check(resumed.ok && resumed.data.user.name === "Bob", "a second connection resumes Bob's session");
    check(code(await bobPhone.request("auth.resume", { token: "forged-token" })) === "UNAUTHORIZED", "forged token");

    // ---- Legacy data ----
    const channels = await bob.request("channel.list");
    const general = channels.data.channels.find((c) => c.serverId === 0);
    check(channels.ok && general !== undefined, "imported server channel listed");
    const history = await bob.request("message.list", { channelId: general.id, limit: 5 });
    check(history.ok && history.data.messages.length > 0, "imported history readable");
    check(history.data.messages.every((m, i, all) => i === 0 || all[i - 1].id < m.id), "history is oldest first");

    // ---- Messages ----
    const content = "Salut - ça va ?\r\nseparators \r and \"quotes\" stay";
    const sent = await bob.request("message.send", { channelId: general.id, content });
    check(sent.ok && sent.data.message.content === content, "message stored verbatim");
    const created = await bill.waitEvent((e) => e.event === "message.created" && e.data.message.id === sent.data.message.id);
    check(created?.data.message.content === content, "Bill receives it in real time");
    check(
        (await bobPhone.waitEvent((e) => e.event === "message.created" && e.data.message.id === sent.data.message.id)) !== null,
        "Bob's other device receives it too",
    );

    // Sent again after a lost reply: same message, no second event.
    const first = await bob.request("message.send", { channelId: general.id, content: "once", clientId: "smoke-1" });
    const retry = await bob.request("message.send", { channelId: general.id, content: "once", clientId: "smoke-1" });
    check(first.ok && retry.ok && retry.data.message.id === first.data.message.id, "a message sent again is stored once");
    await bill.waitEvent((e) => e.event === "message.created" && e.data.message.id === first.data.message.id);
    check(
        bill.events.filter((e) => e.event === "message.created" && e.data.message.clientId === "smoke-1").length === 1,
        "a message sent again is announced once",
    );
    check(code(await bob.request("message.send", { channelId: general.id, content: "x", clientId: "a b" })) === "BAD_REQUEST", "invalid clientId refused");

    const edited = await bob.request("message.edit", { messageId: sent.data.message.id, content: "edited" });
    check(edited.ok && edited.data.message.editedAt !== null, "Bob edits his message");
    check(code(await bill.request("message.edit", { messageId: sent.data.message.id, content: "x" })) === "FORBIDDEN", "Bill cannot edit it");
    check((await bill.waitEvent((e) => e.event === "message.updated")) !== null, "edit event received");

    const page = await bill.request("message.list", { channelId: general.id, before: sent.data.message.id, limit: 1 });
    check(page.ok && page.data.messages.length === 1 && page.data.messages[0].id < sent.data.message.id, "pagination with before");

    check((await bill.request("message.delete", { messageId: sent.data.message.id })).ok === false, "Bill cannot delete Bob's message");
    check((await bob.request("message.delete", { messageId: sent.data.message.id })).ok, "Bob deletes his message");
    check(
        (await bill.waitEvent((e) => e.event === "message.deleted" && e.data.messageId === sent.data.message.id)) !== null,
        "delete event received",
    );

    // ---- Servers, invites, channels ----
    const server = await bob.request("server.create", { name: "Smoke" });
    check(server.ok && server.data.channels[0]?.name === "general", "server created with a general channel");
    const serverId = server.data.server.id;
    const invite = await bob.request("invite.create", { serverId, maxUses: 1 });
    check(invite.ok && invite.data.invite.code.length >= 10, "invite created");
    const joined = await bill.request("invite.accept", { code: invite.data.invite.code });
    check(joined.ok && joined.data.channels.length === 1, "Bill joins with the invite");
    check((await bob.waitEvent((e) => e.event === "server.member_joined" && e.data.serverId === serverId)) !== null, "member joined event");

    const bull = await new Client("bull").connect();
    await bull.request("auth.login", { name: "Bull", password: "pass" });
    check(code(await bull.request("invite.accept", { code: invite.data.invite.code })) === "NOT_FOUND", "single-use invite is spent");

    check(code(await bill.request("channel.create", { serverId, name: "x" })) === "FORBIDDEN", "members cannot create channels");
    const channel = await bob.request("channel.create", { serverId, name: "random" });
    check(channel.ok, "owner creates a channel");
    check((await bill.waitEvent((e) => e.event === "channel.created" && e.data.channel.id === channel.data.channel.id)) !== null, "channel event");

    // ---- Members and roles ----
    check(code(await bill.request("member.setRole", { serverId, userId: 2, role: "admin" })) === "FORBIDDEN", "members cannot give roles");
    check((await bob.request("member.setRole", { serverId, userId: 1, role: "admin" })).ok, "owner makes Bill an admin");
    check(
        (await bill.waitEvent((e) => e.event === "server.member_updated" && e.data.userId === 1 && e.data.role === "admin")) !== null,
        "role change event",
    );
    check(code(await bill.request("member.remove", { serverId, userId: 0 })) === "FORBIDDEN", "an admin cannot remove the owner");
    check(code(await bob.request("server.leave", { serverId })) === "BAD_REQUEST", "the owner cannot leave");
    check((await bill.request("server.leave", { serverId })).ok, "Bill leaves the server");
    check((await bob.waitEvent((e) => e.event === "server.member_left" && e.data.userId === 1)) !== null, "member left event");
    const back = await bob.request("invite.create", { serverId });
    await bill.request("invite.accept", { code: back.data.invite.code });
    check((await bob.request("member.remove", { serverId, userId: 1 })).ok, "owner removes Bill");
    check(
        (await bill.waitEvent((e) => e.event === "server.member_left" && e.data.userId === 1)) !== null,
        "the removed member is told",
    );
    await bill.request("invite.accept", { code: (await bob.request("invite.create", { serverId })).data.invite.code });

    // ---- Direct messages ----
    const dm = await bob.request("dm.open", { userIds: [2] });
    check(dm.ok && dm.data.channel.kind === "dm", "direct message opened");
    const again = await bob.request("dm.open", { userIds: [2] });
    check(again.ok && again.data.channel.id === dm.data.channel.id && again.data.created === false, "same DM reused");
    check(code(await bill.request("message.list", { channelId: dm.data.channel.id })) === "NOT_FOUND", "DM hidden from others");

    check(code(await bill.request("server.delete", { serverId })) === "FORBIDDEN", "members cannot delete the server");
    check((await bob.request("server.delete", { serverId })).ok, "owner deletes the server");
    check((await bill.waitEvent((e) => e.event === "server.deleted" && e.data.serverId === serverId)) !== null, "server deleted event");

    // ---- Malformed frames ----
    for (const frame of ["", "{", "[]", "null", '{"id":"x"}', '{"id":1,"type":"user.list"}', '{"id":"x","type":"nope"}', '{"id":"x","type":"message.send","payload":[]}']) {
        const reply = await bob.raw(frame, frame.includes('"id":"x"') ? "x" : null);
        check(reply.ok === false && reply.error.code === "BAD_REQUEST", `malformed ${JSON.stringify(frame)} -> BAD_REQUEST`);
    }

    // Former use-after-free: a client vanishes, then an event targets it.
    bill.close();
    await new Promise((r) => setTimeout(r, 200));
    check((await bob.request("message.send", { channelId: general.id, content: "after Bill left" })).ok, "event after a disconnect is safe");

    // ---- Logout revokes the token ----
    check((await bobPhone.request("auth.logout")).ok, "logout");
    const revoked = await new Client("bob-tablet").connect();
    check(code(await revoked.request("auth.resume", { token: bobLogin.data.token })) === "UNAUTHORIZED", "revoked token refused");
    revoked.close();

    // ---- Account: sessions, password change and deletion close the other devices ----
    const carol = await new Client("carol").connect();
    const carolPhone = await new Client("carol-phone").connect();
    const carolName = `Carol${Date.now() % 100000}`;
    check((await carol.request("auth.register", { name: carolName, password: "carol password" })).ok, "Carol registers");
    await carol.request("auth.login", { name: carolName, password: "carol password", device: "laptop" });
    const phoneLogin = await carolPhone.request("auth.login", { name: carolName, password: "carol password", device: "phone" });
    const sessions = await carol.request("session.list");
    check(
        sessions.ok && sessions.data.sessions.length === 2 && sessions.data.sessions.filter((x) => x.current).length === 1,
        "sessions listed, the current one marked",
    );
    const phoneClosed = new Promise((resolve) => carolPhone.ws.addEventListener("close", () => resolve(true)));
    check(
        code(await carol.request("auth.password", { currentPassword: "wrong password", newPassword: "carol new password" })) === "UNAUTHORIZED",
        "password change needs the current password",
    );
    check((await carol.request("auth.password", { currentPassword: "carol password", newPassword: "carol new password" })).ok, "password changed");
    check(await Promise.race([phoneClosed, new Promise((r) => setTimeout(() => r(false), 2000))]), "the other device is disconnected");
    const phoneAgain = await new Client("carol-phone-2").connect();
    check(code(await phoneAgain.request("auth.resume", { token: phoneLogin.data.token })) === "UNAUTHORIZED", "its session is revoked");
    phoneAgain.close();

    check(code(await carol.request("auth.delete", { password: "carol password" })) === "UNAUTHORIZED", "deletion needs the password");
    check((await carol.request("auth.delete", { password: "carol new password" })).ok, "account deleted");
    check(code(await carol.request("server.list")) === "UNAUTHORIZED", "the deleting connection is signed out");
    check((await bob.waitEvent((e) => e.event === "user.deleted")) !== null, "others are told");
    carol.close();

    // ---- Fuzz: random requests from a fresh session, the server must keep answering ----
    const types = ["session.list", "session.revoke", "server.leave", "member.remove", "member.setRole", "server.list", "server.create",
        "server.delete", "invite.create", "invite.accept", "channel.list", "channel.create", "channel.delete", "dm.open", "message.list",
        "message.send", "message.edit", "message.delete", "user.list", "user.update", "x"];
    const keys = ["displayName", "avatar", "statusText", "sessionId", "userId", "role", "serverId", "channelId", "messageId", "name",
        "content", "code", "before", "limit", "userIds", "maxUses"];
    const values = () => [0, 1, -1, 2 ** 63, 1.5, "", "x".repeat(70), null, [], [1, 2], {}, true][Math.floor(Math.random() * 12)];
    const deadline = Date.now() + fuzzSeconds * 1000;
    let sentFrames = 0;
    let limited = 0;
    while (Date.now() < deadline) {
        const payload = Object.fromEntries(keys.filter(() => Math.random() < 0.4).map((k) => [k, values()]));
        const reply = await bull.request(types[Math.floor(Math.random() * types.length)], payload);
        if (reply.error?.code === "RATE_LIMITED") {
            limited++;
            await new Promise((r) => setTimeout(r, 50));
        }
        sentFrames++;
    }
    check((await bob.request("server.list")).ok, `server still answers after ${sentFrames} fuzz requests (${limited} rate limited)`);

    // ---- Authentication rate limit (last: it uses up this address's attempts) ----
    let rateLimited = false;
    for (let i = 0; i < 15 && !rateLimited; i++)
        rateLimited = code(await bull.request("auth.login", { name: "Bull", password: "wrong" })) === "RATE_LIMITED";
    check(rateLimited, "repeated login attempts are rate limited");

    bull.close();
    bobPhone.close();
    bob.close();
    console.log(failures === 0 ? "All checks passed" : `${failures} check(s) failed`);
    process.exit(failures === 0 ? 0 : 1);
}

main().catch((error) => {
    console.error(error);
    process.exit(1);
});
