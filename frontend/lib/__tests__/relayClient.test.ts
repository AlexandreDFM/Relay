import { Opcode, RelayError } from "../protocol";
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
    it("matches replies to requests in order and ignores events in between", async () => {
        const client = createClient();
        const events: unknown[] = [];
        client.onEvent((event) => events.push(event));
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const first = client.request(Opcode.ListServers);
        const second = client.request(Opcode.ListChats);
        await flush();
        expect(socket.sent).toEqual(["5", "4"]);

        socket.receive('600 {"event":"user.online","userId":2}');
        socket.receive('200 {"servers":[]}');
        socket.receive('200 {"chats":[{"id":1}]}');

        await expect(first).resolves.toEqual({ servers: [] });
        await expect(second).resolves.toEqual({ chats: [{ id: 1 }] });
        expect(events).toEqual([{ event: "user.online", userId: 2 }]);
        client.stop();
    });

    it("encodes arguments with \\r and keeps the message verbatim", async () => {
        const client = createClient();
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const request = client.request(Opcode.SendMessage, -1, 3, "a - b / c");
        await flush();
        expect(socket.sent[0]).toBe("3\r-1\r3\ra - b / c");
        socket.receive('200 {"message":{"id":1}}');
        await request;
        client.stop();
    });

    it("rejects with the server status and message", async () => {
        const client = createClient();
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const request = client.request(Opcode.Login, "Bob", "bad");
        await flush();
        socket.receive('401 {"error":"invalid credentials"}');
        await expect(request).rejects.toEqual(new RelayError(401, "invalid credentials"));
        client.stop();
    });

    it("fails pending requests when the connection drops, then reconnects", async () => {
        const client = createClient();
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const request = client.request(Opcode.ListUsers);
        await flush();
        socket.close();
        await expect(request).rejects.toMatchObject({ status: 0 });
        expect(client.connectionState).toBe("closed");

        await new Promise((resolve) => setTimeout(resolve, 50));
        expect(FakeSocket.instances).toHaveLength(2);
        client.stop();
    });

    it("runs onConnected before releasing queued requests", async () => {
        const order: string[] = [];
        const client = createClient({
            onConnected: async (send) => {
                order.push("login");
                await send(Opcode.Login, "Bob", "pass");
            },
        });
        client.start();
        const queued = client.request(Opcode.ListServers).then(() => order.push("servers"));
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();
        expect(socket.sent).toEqual(["0\rBob\rpass"]);

        socket.receive('200 {"user":{"id":0}}');
        await flush();
        expect(socket.sent).toEqual(["0\rBob\rpass", "5"]);
        socket.receive('200 {"servers":[]}');
        await queued;
        expect(order).toEqual(["login", "servers"]);
        client.stop();
    });

    it("resets the connection when a reply never comes", async () => {
        const client = createClient({ requestTimeoutMs: 30 });
        client.start();
        const socket = FakeSocket.instances[0];
        socket.open();
        await flush();

        const request = client.request(Opcode.ListUsers);
        await expect(request).rejects.toMatchObject({ status: 0, message: "request timed out" });
        expect(socket.readyState).toBe(3);
        client.stop();
    });
});
