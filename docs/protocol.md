# Relay WebSocket protocol — v1.1

The Relay server speaks a small text protocol over a single WebSocket connection
(`ws://<host>:8080` by default, `wss://` behind a TLS reverse proxy).

Version 1.1 keeps the opcodes of v1 but fixes its framing:

- **exactly one reply per request**, sent in request order;
- replies and events carry a **JSON body**, so content may contain any character;
- the last argument of a request keeps every remaining byte (separators included).

## Frames

| Direction | Format | Example |
|---|---|---|
| Request (client → server) | `<opcode>\r<arg1>\r<arg2>…` | `3\r0\r0\rHello - world` |
| Reply (server → client) | `<status> <json object>` | `200 {"message":{…}}` |
| Event (server → client) | `600 <json object>` | `600 {"event":"message.created",…}` |

Because replies always come back in request order on a connection, a client can match
them with a FIFO queue. Frames whose status is `600` are events, never replies.

Frames are limited to 64 KiB.

## Status codes

| Code | Meaning | Body |
|---|---|---|
| `200` | Success | depends on the command |
| `400` | Malformed request or invalid argument | `{"error": "…"}` |
| `401` | Not logged in, or wrong credentials | `{"error": "…"}` |
| `403` | Logged in but not allowed | `{"error": "…"}` |
| `404` | Unknown server, chat, message or invite | `{"error": "…"}` |
| `409` | Conflict (user name taken) | `{"error": "…"}` |
| `500` | Server error | `{"error": "internal error"}` |
| `600` | Event (see below) | `{"event": "…", …}` |

## Objects

```jsonc
// User
{ "id": 0, "name": "Bob", "online": true }

// Server
{ "id": 0, "name": "my server", "invite": "XIqPWbBKs6C0", "owner": 0, "members": [0, 1], "chats": [0, 7] }

// Chat (serverId is -1 for a private chat)
{ "id": 7, "name": "general", "invite": "Epx7QF3C7XXw", "owner": 0, "members": [0, 1], "serverId": 0 }

// Message (dates are ISO 8601; editedAt is null when never edited)
{ "id": 3, "chatId": 7, "authorId": 0, "content": "Hi", "createdAt": "2026-12-10T14:41:00Z", "editedAt": null }
```

## Commands

`serverId` is `-1` for private chats. Ids are decimal integers.

| Opcode | Name | Arguments | Reply body | Auth |
|---|---|---|---|---|
| `0` | login | `name`, `password` | `{"user": User}` | — |
| `1` | logout | — | `{}` | ✓ |
| `2` | register | `name`, `password` | `{"user": User}` (does not log in) | must be logged out |
| `3` | send message | `serverId`, `chatId`, `content` | `{"message": Message}` | member |
| `4` | list chats | — | `{"chats": [Chat]}` | ✓ |
| `5` | list servers | — | `{"servers": [Server]}` | ✓ |
| `6` | edit message | `serverId`, `chatId`, `messageId`, `content` | `{"message": Message}` | author |
| `7` | list messages | `serverId`, `chatId`, `limit` (1–200) | `{"messages": [Message]}` oldest first, the last `limit` ones | member |
| `8` | create server | `name` | `{"server": Server}` (with a `general` chat) | ✓ |
| `9` | create chat | `serverId`, `name` | `{"chat": Chat}` | server owner, or anyone for a private chat |
| `10` | delete server | `serverId` | `{"serverId": n}` | server owner |
| `11` | delete chat | `serverId`, `chatId` | `{"serverId": n, "chatId": n}` | server owner, or chat owner for a private chat |
| `12` | join server | `invite` | `{"server": Server}` (joins every chat of the server) | ✓ |
| `13` | join chat | `serverId`, `invite` | `{"chat": Chat}` | ✓ (server member for a server chat) |
| `14` | list users | — | `{"users": [User]}` with presence | ✓ |

Validation rules:

- user names: 1–32 bytes, chat and server names: 1–64 bytes, no control characters, trimmed;
- passwords: 4–128 characters;
- messages: up to 4000 bytes, not blank.

## Events

Events go to the other sessions concerned (the session that sent the request gets the reply instead).

| Event | Body | Sent to |
|---|---|---|
| `message.created` | `serverId`, `chatId`, `message` | chat members |
| `message.updated` | `serverId`, `chatId`, `message` | chat members |
| `chat.created` | `chat` | chat members |
| `chat.deleted` | `serverId`, `chatId` | former chat members |
| `server.deleted` | `serverId` | former server members |
| `member.joined` | `serverId`, `chatId` (chat join only), `userId` | existing members |
| `user.online` | `userId` | every logged-in session |
| `user.offline` | `userId` | every logged-in session |

## Example session

```text
→ 0\rBob\rpass
← 200 {"user":{"id":0,"name":"Bob","online":true}}
→ 3\r0\r0\rSalut - ça va ?
← 200 {"message":{"id":2,"chatId":0,"authorId":0,"content":"Salut - ça va ?","createdAt":"2026-12-10T14:41:00Z","editedAt":null}}
   (Bill receives) 600 {"event":"message.created","serverId":0,"chatId":0,"message":{…}}
→ 7\r0\r0\r50
← 200 {"messages":[…]}
```

## Changes from v1

| v1 | v1.1 |
|---|---|
| Several replies per command (`createChat` sent up to 4) | One reply per request |
| `-` and `/` separators in replies (broken by any message containing them) | JSON bodies |
| `200-<id>-You are connected` | `200 {"user":{…}}` |
| `600-New message on Chat 1` (client had to refetch) | `600 {"event":"message.created", "message":{…}}` |
| Guessable invites (`invite 0`, `invite_chat 3`) | Random 12-character codes (legacy ones are replaced on load) |
| Message content split on `\r` and suffixed with a space | Content kept verbatim |
| No opcode to list users | `14` list users, with presence events |

The next protocol version (v2, JSON requests with ids, sessions tokens) is described in
[UPDATE.md](../UPDATE.md#phase-2--protocole-v2-sqlite-et-serveur-asynchrone).
