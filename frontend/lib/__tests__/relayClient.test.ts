import { RelayError } from "../protocol";
import { RelayClient } from "../relayClient";

/** In-memory WebSocket driven by the test. */
class FakeSocket {
    static instances: FakeSocket[] = [];
    readyState = 0;
    sent: string[] = [];
    onopen: (() => void) | null = null;
    onmessage: ((event: { data: string }) => void) | null = null;
    onclose: (() => void) | null = null;
    onerror: (() => void) | null = null;

    constructor(readonly url: string) {
        FakeSocket.instances.push(this);
    }

    send(frame: string) {
        this.sent.push(frame);
    }

    close() {
        if (this.readyState === 3) return;
        this.readyState = 3;
        this.onclose?.();
    }

    // test helpers
    open() {
        this.readyState = 1;
        this.onopen?.();
    }

    receive(frame: string) {
        this.onmessage?.({ data: frame });
    }

    /** Last request sent, parsed. */
    lastRequest(): { id: string; type: string; payload: Record<string, unknown> } {
        return JSON.parse(this.sent.at(-1) ?? "{}");
    }

    reply(id: string, data: object = {}) {
        this.receive(JSON.stringify({ id, ok: true, data }));
    }

    fail(id: string, code: string, message = "failed") {
        this.receive(JSON.stringify({ id, ok: false, error: { code, message } }));
    }
}

const flush = () => new Promise<void>((resolve) => setImmediate(resolve));

function createClient(options: Partial<ConstructorParameters<typeof RelayClient>[0]> = {}) {
    return new RelayClient({
        url: "ws://test",
        WebSocketImpl: FakeSocket as unknown as typeof WebSocket,
        requestTimeoutMs: 1000,
        minReconnectDelayMs: 10,
        maxReconnectDelayMs: 20,
        ...options,
    });
}

beforeEach(() => {
    FakeSocket.instances = [];
});

describe("RelayClient", () => {
    it("matches replies by id, in any order, and ignores events in between", async () => {
        const client = createClient();
        const events: unknown[] = [];
        client.onEvent((event) => events.push(event));
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const servers = client.request("server.list", {});
        const users = client.request("user.list", {});
        await flush();
        const [first, second] = socket.sent.map((frame) => JSON.parse(frame));
        expect(first).toEqual({ id: expect.any(String), type: "server.list", payload: {} });
        expect(second.type).toBe("user.list");
        expect(first.id).not.toBe(second.id);

        socket.receive(JSON.stringify({ event: "presence.updated", data: { userId: 2, online: true } }));
        socket.reply(second.id, { users: [] });
        socket.reply(first.id, { servers: [{ id: 1 }] });

        await expect(users).resolves.toEqual({ users: [] });
        await expect(servers).resolves.toEqual({ servers: [{ id: 1 }] });
        expect(events).toEqual([{ event: "presence.updated", data: { userId: 2, online: true } }]);
    });

    it("rejects with the server error code", async () => {
        const client = createClient();
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const edit = client.request("message.edit", { messageId: 3, content: "x" });
        await flush();
        expect(socket.lastRequest().payload).toEqual({ messageId: 3, content: "x" });
        socket.fail(socket.lastRequest().id, "FORBIDDEN", "only the author can edit this message");
        await expect(edit).rejects.toMatchObject({
            code: "FORBIDDEN",
            message: "only the author can edit this message",
        });
    });

    it("waits for onConnected (session resume) before sending queued requests", async () => {
        const client = createClient({
            onConnected: async (send) => {
                await send("auth.resume", { token: "t" });
            },
        });
        client.start();
        const list = client.request("channel.list", {});
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        expect(socket.sent).toHaveLength(1);
        expect(socket.lastRequest()).toMatchObject({ type: "auth.resume", payload: { token: "t" } });
        socket.reply(socket.lastRequest().id, { user: { id: 0 } });
        await flush();
        await flush();

        expect(socket.lastRequest().type).toBe("channel.list");
        socket.reply(socket.lastRequest().id, { channels: [] });
        await expect(list).resolves.toEqual({ channels: [] });
    });

    it("times out a request without closing the connection", async () => {
        jest.useFakeTimers();
        try {
            const client = createClient();
            client.start();
            const socket = FakeSocket.instances[0];
            socket.open();
            await Promise.resolve();
            await Promise.resolve();

            const slow = client.request("server.list", {});
            await Promise.resolve();
            const id = socket.lastRequest().id;
            jest.advanceTimersByTime(1001);
            await expect(slow).rejects.toMatchObject({ code: "NETWORK" });
            expect(socket.readyState).toBe(1);

            // A late reply is ignored.
            socket.reply(id, { servers: [] });
        } finally {
            jest.useRealTimers();
        }
    });

    it("fails pending requests when the connection drops, then reconnects", async () => {
        const states: string[] = [];
        const client = createClient();
        client.onStateChange((state) => states.push(state));
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const pending = client.request("server.list", {});
        await flush();
        socket.close();
        await expect(pending).rejects.toBeInstanceOf(RelayError);
        await expect(pending).rejects.toMatchObject({ code: "NETWORK" });

        await new Promise((resolve) => setTimeout(resolve, 40));
        expect(FakeSocket.instances).toHaveLength(2);
        expect(states).toEqual(["connecting", "authenticating", "open", "closed", "connecting"]);
        client.stop();
    });

    it("rejects queued requests when stopped", async () => {
        const client = createClient();
        client.start();
        const queued = client.request("server.list", {});
        client.stop();
        await expect(queued).rejects.toMatchObject({ code: "NETWORK" });
    });
});
