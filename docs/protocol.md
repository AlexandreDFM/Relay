# Relay WebSocket protocol — v2

The Relay server speaks JSON over a single WebSocket connection (`ws://<host>:8080` by default,
`wss://` behind a TLS reverse proxy). This document is the reference for the server
([backend/](../backend/)) and the client ([frontend/lib/protocol.ts](../frontend/lib/protocol.ts)).

## Frames

Every frame is a UTF-8 JSON object sent as a WebSocket text message (64 KiB at most).

### Request (client → server)

```json
{ "id": "c-42", "type": "message.send", "payload": { "channelId": 12, "content": "Salut - ça va ?" } }
```

- `id`: a string chosen by the client (1 to 64 characters), echoed in the reply.
- `type`: the command (see below).
- `payload`: the arguments, an object (may be omitted when empty).

### Reply (server → client)

Exactly one reply per request, with the same `id`. Replies may arrive out of order.

```json
{ "id": "c-42", "ok": true, "data": { "message": { "id": 981, "channelId": 12, "...": "..." } } }
{ "id": "c-42", "ok": false, "error": { "code": "FORBIDDEN", "message": "only the author can edit this message" } }
```

When the request id cannot be read (invalid JSON, missing id), the error reply has `"id": null`.

### Event (server → client)

Pushed at any time to the sessions concerned. Events have no `id`.

```json
{ "event": "message.created", "data": { "message": { "...": "..." } } }
```

The session that made a change gets the reply, not the event; the user's other sessions get the event.

## Error codes

| Code | Meaning |
|---|---|
| `BAD_REQUEST` | Malformed frame, unknown type, invalid or missing field |
| `UNAUTHORIZED` | Not logged in, wrong credentials, expired or revoked session token |
| `FORBIDDEN` | Logged in but not allowed (e.g. not the owner) |
| `NOT_FOUND` | Unknown server, channel, message, user or invite — also for anything the user cannot see |
| `CONFLICT` | User name already taken |
| `RATE_LIMITED` | Too many requests (see [Limits](#limits)) |
| `INTERNAL` | Server error |

## Objects

Ids are integers. Dates are ISO 8601 strings in UTC (`2026-12-10T14:41:00Z`); messages imported
from v1 keep their original local time without a zone (`2024-11-03T21:15:08`).

```jsonc
// User
{ "id": 0, "name": "Bob", "displayName": "Bob M.", "avatar": "data:image/jpeg;base64,…", "statusText": null, "online": true }

// Server: members with their role ("owner", "admin" or "member")
{ "id": 0, "name": "my BBB Serv", "ownerId": 0, "createdAt": "…",
  "members": [{ "userId": 0, "role": "owner" }, { "userId": 1, "role": "member" }] }

// Channel: "text" channels belong to a server, "dm" channels (direct messages) do not.
// memberIds lists who can read it: the server members, or the DM participants.
{ "id": 12, "serverId": 0, "kind": "text", "name": "general", "position": 0, "createdAt": "…",
  "memberIds": [0, 1, 2] }
{ "id": 40, "serverId": null, "kind": "dm", "name": "", "position": 0, "createdAt": "…", "memberIds": [0, 2] }

// Message
{ "id": 981, "channelId": 12, "authorId": 0, "content": "Salut - ça va ?",
  "createdAt": "…", "editedAt": null }
// A message sent with a clientId also carries it: "clientId": "m-1f3a…"

// Invite
{ "code": "k3J9xQm2PaL0", "serverId": 0, "createdBy": 0, "createdAt": "…",
  "expiresAt": null, "maxUses": 10, "uses": 3 }
```

## Commands

Every command except `auth.register`, `auth.login` and `auth.resume` needs a logged-in session.

### Authentication

| Type | Payload | Data | Notes |
|---|---|---|---|
| `auth.register` | `name`, `password` | `user` | Name: 1–32 bytes, unique (case-insensitive). Password: 8–128 characters. Does not log in. |
| `auth.login` | `name`, `password`, `device?` | `user`, `token`, `expiresAt` | Opens a session. Keep the token: it is shown only once. |
| `auth.resume` | `token` | `user`, `expiresAt` | Logs this connection in with a session token, e.g. after a reconnection. Extends the session. |
| `auth.logout` | — | — | Revokes the session token. |
| `auth.password` | `currentPassword`, `newPassword` | — | Changes the password and revokes every other session; their connections are closed. |
| `auth.delete` | `password` | — | Deletes the account (see below). This connection stays open, signed out. Refused with `CONFLICT` while the user owns a server. |
| `session.list` | — | `sessions` | The user's sessions: `id`, `device`, `createdAt`, `lastSeenAt`, `current`. |
| `session.revoke` | `sessionId` | — | Revokes one of the user's sessions and closes its connections. Revoking the current one signs this connection out. |
| `user.list` | — | `users` | Every user, with presence. |
| `user.update` | `displayName?`, `avatar?`, `statusText?` | `user` | Changes the user's profile. An absent field stays as it is; `null` or an empty string removes it. Display name: 1–32 bytes. Status: 1–128 bytes. Avatar: a base64 data URL of a JPEG, PNG or WebP image, at most 48 KiB. |

A deleted account cannot log in, and its name can be taken again. It leaves its servers and
conversations; its messages stay, with their `authorId`. Clients show such authors, missing from
`user.list`, as deleted users.

Session tokens are 256-bit random values. The server stores only their BLAKE2b hash. A session
expires after 30 days without use (`RELAY_SESSION_TTL_DAYS`). Passwords are stored as Argon2id hashes.

### Servers and invites

| Type | Payload | Data | Rights |
|---|---|---|---|
| `server.list` | — | `servers` | Servers the user belongs to |
| `server.create` | `name` | `server`, `channels` | Anyone. The creator is the owner; a `general` channel is created. |
| `server.delete` | `serverId` | — | Owner. Removes the channels, messages and invites. |
| `invite.create` | `serverId`, `expiresInSeconds?` (60 – 30 days), `maxUses?` (1–1000) | `invite` | Any member |
| `invite.accept` | `code` | `server`, `channels` | Anyone with a valid code. Accepting again changes nothing. |
| `server.leave` | `serverId` | — | Any member but the owner, who deletes the server instead. |
| `member.remove` | `serverId`, `userId` | — | The owner removes anyone else; an admin removes plain members. |
| `member.setRole` | `serverId`, `userId`, `role` (`admin` or `member`) | — | Owner. The owner's own role cannot change. |

### Channels and direct messages

| Type | Payload | Data | Rights |
|---|---|---|---|
| `channel.list` | — | `channels` | Every channel the user can read (server channels and DMs) |
| `channel.create` | `serverId`, `name` | `channel` | Server owner or admin |
| `channel.delete` | `channelId` | — | Server owner or admin; not for DMs |
| `dm.open` | `userIds` (1–9 other users) | `channel`, `created` | Returns the existing conversation with exactly these members, or creates it |

### Messages

| Type | Payload | Data | Rights |
|---|---|---|---|
| `message.list` | `channelId`, `before?` (message id), `limit?` (1–100, default 50) | `messages` (oldest first), `hasMore` | Channel members |
| `message.send` | `channelId`, `content`, `clientId?` | `message` | Channel members. Content: 1–4000 bytes, not blank, kept verbatim. |
| `message.edit` | `messageId`, `content` | `message` | Author |
| `message.delete` | `messageId` | — | Author, or server owner/admin |

To load older messages, send `message.list` again with `before` set to the oldest id received,
while `hasMore` is true.

`clientId` (1–64 letters, digits, `-` or `_`) is an id the client picks for a message it sends. When
the connection drops before the reply, the client sends the message again with the same `clientId`:
the server then returns the message it already stored, without storing or announcing it twice.
A `clientId` belongs to its author and to one channel.

## Events

| Event | Data | Sent to |
|---|---|---|
| `presence.updated` | `userId`, `online` | Every logged-in session |
| `user.created` | `user` | Every logged-in session |
| `user.updated` | `user` | Every logged-in session but the one that made the change |
| `user.deleted` | `userId` | Every logged-in session |
| `server.created` | `server`, `channels` | The creator's other sessions |
| `server.deleted` | `serverId` | Former members |
| `server.member_joined` | `serverId`, `userId`, `role` | Server members |
| `server.member_left` | `serverId`, `userId` | Server members, the one who left or was removed included |
| `server.member_updated` | `serverId`, `userId`, `role` | Server members |
| `channel.created` | `channel` | Channel members |
| `channel.deleted` | `channelId`, `serverId` | Former channel members |
| `message.created` / `message.updated` | `message` | Channel members |
| `message.deleted` | `channelId`, `messageId` | Channel members |

A client that receives an event about something it does not know (an unknown channel or user)
should reload its lists.

## Limits

- Frames: 64 KiB. Request ids: 64 characters.
- Each connection may send 20 requests per second, with bursts of 40; beyond that the server
  answers `RATE_LIMITED`.
- `auth.register`, `auth.login` and `auth.resume`: 10 attempts per client address, then one every
  6 seconds. Behind a reverse proxy, set `RELAY_TRUST_PROXY=1` so that the address is read from
  `X-Forwarded-For`.
- `auth.password` and `auth.delete`: 10 attempts per account, then one every 6 seconds.
- Browsers must connect from an allowed origin when `RELAY_ALLOWED_ORIGINS` is set.

## Example session

```text
→ {"id":"1","type":"auth.login","payload":{"name":"Bob","password":"pass"}}
← {"id":"1","ok":true,"data":{"user":{"id":0,"name":"Bob","online":true},"token":"q8…","expiresAt":"2027-01-09T14:41:00Z"}}
→ {"id":"2","type":"channel.list"}
← {"id":"2","ok":true,"data":{"channels":[{"id":0,"serverId":0,"kind":"text","name":"Super BBB",…}]}}
→ {"id":"3","type":"message.send","payload":{"channelId":0,"content":"Hello - world"}}
← {"id":"3","ok":true,"data":{"message":{"id":17,"channelId":0,"authorId":0,"content":"Hello - world",…}}}
   (Bill receives {"event":"message.created","data":{"message":{…}}})
```

## Changes from v1

| v1 / v1.1 | v2 |
|---|---|
| `<opcode>\r<args>` text frames, replies matched in order | JSON requests with an `id`, replies matched by id |
| Status codes (`200`, `403`, …) | `ok` flag and error codes (`FORBIDDEN`, …) |
| Password sent again on every reconnection | Session token (`auth.resume`), revocable with `auth.logout` |
| Plain-text passwords in `User.json` | Argon2id hashes in SQLite |
| JSON files rewritten on every change | SQLite database with versioned migrations |
| Chats inside or outside servers | Server `text` channels and `dm` channels |
| Per-chat message ids, whole history loaded | Global message ids, pagination with `before` |
| Permanent invites per server and per chat | Server invites with optional expiry and use limit |
| — | `message.delete`, `dm.open`, `user.created`, `clientId` on `message.send`, rate limiting, profiles (`user.update`) |

On first start, the server imports the v1 JSON files found in `RELAY_DATA_DIR` (or the demo seed)
into the database: user ids are kept and passwords are hashed.
