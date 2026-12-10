import type { Chat, Message } from "@/lib/protocol";

import { applyEvent, emptyData, upsertMessage, type DataState } from "../reducers";

const chat: Chat = { id: 7, name: "general", invite: "x", owner: 0, members: [0, 1], serverId: 2 };

function message(id: number, authorId = 1, content = `m${id}`): Message {
    return { id, chatId: 7, authorId, content, createdAt: "2026-12-10T10:00:00Z", editedAt: null };
}

function state(patch: Partial<DataState> = {}): DataState {
    return {
        ...emptyData,
        user: { id: 0, name: "Bob", online: true },
        users: { 1: { id: 1, name: "Bill", online: false } },
        chats: { 7: chat },
        servers: { 2: { id: 2, name: "Team", invite: "y", owner: 0, members: [0, 1], chats: [7] } },
        ...patch,
    };
}

describe("upsertMessage", () => {
    it("inserts in id order and replaces existing messages", () => {
        const list = upsertMessage(upsertMessage([message(1)], message(3)), message(2));
        expect(list.map((m) => m.id)).toEqual([1, 2, 3]);
        expect(upsertMessage(list, message(2, 1, "edited"))[1].content).toBe("edited");
    });
});

describe("applyEvent", () => {
    it("adds new messages, counts unread and notifies when the chat is not open", () => {
        const { patch, refresh } = applyEvent(state(), {
            event: "message.created",
            serverId: 2,
            chatId: 7,
            message: message(1),
        });
        expect(refresh).toBe(false);
        expect(patch.messages?.[7]).toHaveLength(1);
        expect(patch.unread).toEqual({ 7: 1 });
        expect(patch.notifications?.[0]).toMatchObject({ chatId: 7, authorId: 1 });
    });

    it("does not count messages of the open chat as unread", () => {
        const { patch } = applyEvent(state({ activeChatId: 7 }), {
            event: "message.created",
            serverId: 2,
            chatId: 7,
            message: message(1),
        });
        expect(patch.unread).toBeUndefined();
        expect(patch.notifications).toBeUndefined();
    });

    it("updates presence and asks for a refresh on unknown users", () => {
        expect(applyEvent(state(), { event: "user.online", userId: 1 }).patch.users?.[1].online).toBe(true);
        expect(applyEvent(state(), { event: "user.online", userId: 42 }).refresh).toBe(true);
    });

    it("removes a deleted server with its chats", () => {
        const { patch } = applyEvent(state({ activeChatId: 7, unread: { 7: 3 } }), {
            event: "server.deleted",
            serverId: 2,
        });
        expect(patch.servers).toEqual({});
        expect(patch.chats).toEqual({});
        expect(patch.unread).toEqual({});
        expect(patch.activeChatId).toBeNull();
    });
});
