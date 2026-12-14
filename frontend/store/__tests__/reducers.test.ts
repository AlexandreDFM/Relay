import type { Channel, Message, Server } from "@/lib/protocol";

import { applyEvent, emptyData, mergeMessages, upsertMessage, type DataState } from "../reducers";

const message = (id: number, channelId = 10, authorId = 1): Message => ({
    id,
    channelId,
    authorId,
    content: `m${id}`,
    createdAt: "2026-12-10T10:00:00Z",
    editedAt: null,
});

const server: Server = {
    id: 3,
    name: "S",
    ownerId: 0,
    createdAt: "",
    members: [
        { userId: 0, role: "owner" },
        { userId: 1, role: "member" },
    ],
};
const channel: Channel = {
    id: 10,
    serverId: 3,
    kind: "text",
    name: "general",
    position: 0,
    createdAt: "",
    memberIds: [0, 1],
};

const state = (patch: Partial<DataState> = {}): DataState => ({
    ...emptyData,
    user: { id: 0, name: "Bob", online: true },
    users: { 0: { id: 0, name: "Bob", online: true }, 1: { id: 1, name: "Bill", online: false } },
    servers: { 3: server },
    channels: { 10: channel },
    ...patch,
});

describe("message lists", () => {
    it("upserts and keeps the list sorted by id", () => {
        const list = upsertMessage(upsertMessage(undefined, message(3)), message(1));
        expect(list.map((m) => m.id)).toEqual([1, 3]);
        expect(upsertMessage(list, { ...message(3), content: "edited" })[1].content).toBe("edited");
    });

    it("merges an older page", () => {
        expect(mergeMessages([message(5), message(6)], [message(3), message(4)]).map((m) => m.id)).toEqual([
            3, 4, 5, 6,
        ]);
    });
});

describe("applyEvent", () => {
    it("adds a new message, counts it as unread and notifies", () => {
        const { patch, refresh } = applyEvent(state(), { event: "message.created", data: { message: message(7) } });
        expect(refresh).toBe(false);
        expect(patch.messages?.[10].map((m) => m.id)).toEqual([7]);
        expect(patch.unread).toEqual({ 10: 1 });
        expect(patch.notifications?.[0]).toMatchObject({ channelId: 10, authorId: 1, preview: "m7" });
    });

    it("does not count messages of the open channel or my own messages", () => {
        expect(
            applyEvent(state({ activeChannelId: 10 }), { event: "message.created", data: { message: message(7) } })
                .patch.unread,
        ).toBeUndefined();
        expect(
            applyEvent(state(), { event: "message.created", data: { message: message(7, 10, 0) } }).patch.unread,
        ).toBeUndefined();
    });

    it("asks for a refresh when the channel is unknown", () => {
        expect(applyEvent(state(), { event: "message.created", data: { message: message(1, 99) } }).refresh).toBe(true);
    });

    it("removes a deleted message and its notification", () => {
        const current = state({
            messages: { 10: [message(1), message(2)] },
            notifications: [{ id: "10:2", channelId: 10, authorId: 1, preview: "", createdAt: "" }],
        });
        const { patch } = applyEvent(current, { event: "message.deleted", data: { channelId: 10, messageId: 2 } });
        expect(patch.messages?.[10].map((m) => m.id)).toEqual([1]);
        expect(patch.notifications).toEqual([]);
    });

    it("drops the channels of a deleted server", () => {
        const { patch } = applyEvent(state({ activeChannelId: 10, messages: { 10: [message(1)] } }), {
            event: "server.deleted",
            data: { serverId: 3 },
        });
        expect(patch.servers).toEqual({});
        expect(patch.channels).toEqual({});
        expect(patch.messages).toEqual({});
        expect(patch.activeChannelId).toBeNull();
    });

    it("adds a joining member to the server and its channels", () => {
        const current = state({ users: { ...state().users, 2: { id: 2, name: "Bull", online: true } } });
        const { patch } = applyEvent(current, {
            event: "server.member_joined",
            data: { serverId: 3, userId: 2, role: "member" },
        });
        expect(patch.servers?.[3].members).toContainEqual({ userId: 2, role: "member" });
        expect(patch.channels?.[10].memberIds).toEqual([0, 1, 2]);
        expect(
            applyEvent(current, { event: "server.member_joined", data: { serverId: 3, userId: 9, role: "member" } })
                .refresh,
        ).toBe(true);
    });

    it("updates presence and adds new users", () => {
        const { patch } = applyEvent(state(), { event: "presence.updated", data: { userId: 1, online: true } });
        expect(patch.users?.[1].online).toBe(true);
        const created = applyEvent(state(), {
            event: "user.created",
            data: { user: { id: 5, name: "Neo", online: false } },
        });
        expect(created.patch.users?.[5].name).toBe("Neo");
    });

    it("removes a member who left, and the whole server when it is us", () => {
        const other = applyEvent(state(), { event: "server.member_left", data: { serverId: 3, userId: 1 } });
        expect(other.patch.servers?.[3].members.map((m) => m.userId)).toEqual([0]);
        expect(other.patch.channels?.[10].memberIds).toEqual([0]);

        const us = applyEvent(state({ messages: { 10: [message(1)] }, activeChannelId: 10 }), {
            event: "server.member_left",
            data: { serverId: 3, userId: 0 },
        });
        expect(us.patch.servers?.[3]).toBeUndefined();
        expect(us.patch.channels?.[10]).toBeUndefined();
        expect(us.patch.messages?.[10]).toBeUndefined();
        expect(us.patch.activeChannelId).toBeNull();
    });

    it("updates a member's role", () => {
        const { patch } = applyEvent(state(), {
            event: "server.member_updated",
            data: { serverId: 3, userId: 1, role: "admin" },
        });
        expect(patch.servers?.[3].members.find((m) => m.userId === 1)?.role).toBe("admin");
    });

    it("forgets a deleted user and reloads the lists", () => {
        const { patch, refresh } = applyEvent(state(), { event: "user.deleted", data: { userId: 1 } });
        expect(patch.users?.[1]).toBeUndefined();
        expect(refresh).toBe(true);
    });

    it("takes a new profile, keeping the known presence", () => {
        const profile = { id: 1, name: "Bill", displayName: "Bill B.", avatar: null, statusText: "Away", online: true };
        const { patch, refresh } = applyEvent(state(), { event: "user.updated", data: { user: profile } });
        expect(refresh).toBe(false);
        expect(patch.users?.[1]).toEqual({ ...profile, online: false });
        expect(patch.user).toBeUndefined();

        const mine = applyEvent(state(), {
            event: "user.updated",
            data: { user: { id: 0, name: "Bob", displayName: "Bobby", online: false } },
        });
        expect(mine.patch.user).toMatchObject({ displayName: "Bobby", online: true });
        expect(mine.patch.users?.[0].displayName).toBe("Bobby");
    });

    it("adds created servers and channels", () => {
        const newServer = { ...server, id: 4 };
        const newChannel = { ...channel, id: 11, serverId: 4 };
        const { patch } = applyEvent(state(), {
            event: "server.created",
            data: { server: newServer, channels: [newChannel] },
        });
        expect(patch.servers?.[4]).toEqual(newServer);
        expect(patch.channels?.[11]).toEqual(newChannel);
    });
});
