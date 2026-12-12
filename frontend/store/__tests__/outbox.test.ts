import type { StoredOutbox } from "@/lib/outboxStorage";
import { FakeSocket } from "@/test-support/FakeSocket";

jest.mock("@/lib/config", () => ({ resolveServerUrl: () => "ws://test" }));
jest.mock("@/lib/storage", () => ({
    loadSession: async () => ({ token: "token", user: { id: 1, name: "Bob", online: true } }),
    saveSession: async () => {},
    clearSession: async () => {},
}));
/** The saved outbox, as the device keeps it between launches. */
const mockDisk: { outbox: StoredOutbox | null } = { outbox: null };
jest.mock("@/lib/outboxStorage", () => ({
    loadOutbox: async () => mockDisk.outbox,
    saveOutbox: async (stored: StoredOutbox) => {
        mockDisk.outbox = JSON.parse(JSON.stringify(stored));
    },
    clearOutbox: async () => {
        mockDisk.outbox = null;
    },
}));

const me = { id: 1, name: "Bob", online: true };
const flush = () => new Promise<void>((resolve) => setImmediate(resolve));

/** Requests of one type sent on a socket, parsed. */
function requests(socket: FakeSocket, type: string): { id: string; payload: Record<string, unknown> }[] {
    return socket.sent.map((frame) => JSON.parse(frame)).filter((request) => request.type === type);
}

function stored(clientId: string, id = 10) {
    return {
        id,
        channelId: 7,
        authorId: 1,
        content: "hi",
        createdAt: "2026-12-11T10:00:00Z",
        editedAt: null,
        clientId,
    };
}

let relay: typeof import("../relay");

/** Starts the app, as a new launch would. */
async function launch(): Promise<void> {
    FakeSocket.instances = [];
    (globalThis as { WebSocket: unknown }).WebSocket = FakeSocket;
    jest.isolateModules(() => {
        relay = require("../relay");
    });
    await relay.useRelay.getState().hydrate();
}

beforeEach(async () => {
    mockDisk.outbox = null;
    await launch();
});

afterEach(() => relay.client.stop());

/** Opens the current socket and accepts the session. */
async function connect(): Promise<FakeSocket> {
    const socket = FakeSocket.instances.at(-1)!;
    socket.open();
    await flush();
    socket.reply(requests(socket, "auth.resume")[0].id, { user: me });
    await flush();
    return socket;
}

describe("outbox", () => {
    it("keeps a message written offline and sends it when the connection opens", async () => {
        relay.useRelay.getState().sendMessage(7, "hi");
        const [queued] = relay.useRelay.getState().outbox[7];
        expect(queued).toMatchObject({ channelId: 7, content: "hi", status: "sending" });

        const socket = await connect();
        const sends = requests(socket, "message.send");
        expect(sends).toHaveLength(1);
        expect(sends[0].payload).toEqual({ channelId: 7, content: "hi", clientId: queued.clientId });

        socket.reply(sends[0].id, { message: stored(queued.clientId) });
        await flush();
        const state = relay.useRelay.getState();
        expect(state.outbox[7]).toBeUndefined();
        expect(state.messages[7].map((m) => m.id)).toEqual([10]);
    });

    it("sends again with the same client id when the reply is lost", async () => {
        const first = await connect();
        relay.useRelay.getState().sendMessage(7, "hi");
        await flush();
        const [sent] = requests(first, "message.send");

        first.close();
        await flush();
        expect(relay.useRelay.getState().outbox[7][0].status).toBe("sending");

        relay.client.reconnectNow();
        const second = await connect();
        const [again] = requests(second, "message.send");
        expect(again.payload.clientId).toBe(sent.payload.clientId);
    });

    it("drops the queued copy when its event arrives before the reply", async () => {
        const socket = await connect();
        relay.useRelay.getState().sendMessage(7, "hi");
        await flush();
        const clientId = relay.useRelay.getState().outbox[7][0].clientId;

        socket.receive(JSON.stringify({ event: "message.created", data: { message: stored(clientId) } }));
        await flush();
        expect(relay.useRelay.getState().outbox[7]).toBeUndefined();
        expect(relay.useRelay.getState().messages[7]).toHaveLength(1);
    });

    it("marks a refused message as failed, then retries or discards it on request", async () => {
        const socket = await connect();
        relay.useRelay.getState().sendMessage(7, "hi");
        await flush();
        const [sent] = requests(socket, "message.send");
        socket.fail(sent.id, "FORBIDDEN", "not allowed");
        await flush();

        const [failed] = relay.useRelay.getState().outbox[7];
        expect(failed).toMatchObject({ status: "failed", error: "not allowed" });

        relay.useRelay.getState().retryMessage(7, failed.clientId);
        await flush();
        const retries = requests(socket, "message.send");
        expect(retries).toHaveLength(2);
        expect(retries[1].payload.clientId).toBe(failed.clientId);
        expect(relay.useRelay.getState().outbox[7][0].status).toBe("sending");

        socket.fail(retries[1].id, "FORBIDDEN");
        await flush();
        relay.useRelay.getState().discardMessage(7, failed.clientId);
        expect(relay.useRelay.getState().outbox[7]).toBeUndefined();
    });

    it("keeps a queued message after the app is closed, and sends it on the next launch", async () => {
        relay.useRelay.getState().sendMessage(7, "hi");
        const [queued] = relay.useRelay.getState().outbox[7];
        expect(mockDisk.outbox).toEqual({ userId: 1, outbox: { 7: [queued] } });

        relay.client.stop();
        await launch();
        expect(relay.useRelay.getState().outbox[7]).toEqual([queued]);

        const socket = await connect();
        const [sent] = requests(socket, "message.send");
        expect(sent.payload.clientId).toBe(queued.clientId);
        socket.reply(sent.id, { message: stored(queued.clientId) });
        await flush();
        expect(mockDisk.outbox).toEqual({ userId: 1, outbox: {} });
    });

    it("forgets the saved outbox on logout", async () => {
        const socket = await connect();
        relay.useRelay.getState().sendMessage(7, "hi");
        expect(mockDisk.outbox?.outbox[7]).toHaveLength(1);

        const done = relay.useRelay.getState().logout();
        await flush();
        socket.reply(requests(socket, "auth.logout")[0].id, {});
        await done;
        expect(mockDisk.outbox).toBeNull();
        expect(relay.useRelay.getState().outbox).toEqual({});
    });

    it("does not give another user's saved outbox, and removes it", async () => {
        relay.client.stop();
        mockDisk.outbox = {
            userId: 2,
            outbox: { 7: [{ clientId: "c-1", channelId: 7, content: "hi", createdAt: "", status: "sending" }] },
        };
        await launch();
        expect(relay.useRelay.getState().outbox).toEqual({});
        expect(mockDisk.outbox).toBeNull();
    });
});
