# Architecture

Relay has two parts: a C++ WebSocket server and an Expo client (web, iOS and Android). They exchange JSON frames over a single WebSocket connection, as specified in [protocol.md](protocol.md).

## Overview

```mermaid
flowchart LR
    subgraph Client["Expo app (frontend/)"]
        Screens["Screens<br/>app/"] --> Store["zustand store<br/>store/relay.ts"]
        Store --> RelayClient["RelayClient<br/>lib/relayClient.ts"]
        Store --> Storage["Session storage<br/>SecureStore / localStorage"]
    end

    subgraph Server["relay_socket_server (backend/)"]
        Listener --> Session
        Session --> Router
        Router --> Handlers["Handlers<br/>auth, chat"]
        Handlers --> AuthService
        Handlers --> ChatService
        AuthService --> Database
        ChatService --> Database
        Session --> SessionRegistry
        Handlers -. events .-> SessionRegistry
    end

    RelayClient <-- "WebSocket: requests, replies, events" --> Listener
    Database --> SQLite[("SQLite<br/>relay.db")]
```

## Server

| Module | Role |
|---|---|
| `net/Listener` | Accepts TCP connections. |
| `net/Session` | One per connection: checks the `Origin` header on the upgrade, reads frames on its own strand, queues writes, and applies the per-connection rate limit. `auth.*` requests, which hash passwords, run on a small worker pool (`RELAY_AUTH_THREADS`) instead of the network threads. |
| `net/SessionRegistry` | Tracks which users are connected, and sends events to them. |
| `Router` | Decodes `{id, type, payload}`, checks authentication, calls the route, and turns exceptions into typed errors. |
| `handlers/AuthHandlers`, `handlers/ChatHandlers` | Map request types (`auth.login`, `message.send`, …) to service calls and events. |
| `services/AuthService` | Registration, Argon2id password checks, session tokens. |
| `services/ChatService` | Servers, members and roles, invites, channels, direct messages, messages. Every method checks the caller's rights. |
| `db/Database`, `db/Migrations` | Thin SQLite wrapper, and the migrations compiled into the binary. |
| `db/LegacyImport` | Imports the version 1 JSON files, or the demo seed, into an empty database. |
| `security/Crypto`, `security/RateLimiter` | Hashing, random tokens and invite codes; token buckets. |

### Request flow

```mermaid
sequenceDiagram
    participant C as Client
    participant S as Session
    participant R as Router
    participant Svc as ChatService
    participant DB as SQLite
    participant Reg as SessionRegistry

    C->>S: {"id":"c7","type":"message.send","payload":{...}}
    S->>S: rate limit (per connection)
    S->>R: handle(frame)
    R->>R: decode, require a signed-in user
    R->>Svc: sendMessage(userId, channelId, content)
    Svc->>DB: check membership, INSERT message
    Svc-->>R: message and recipients
    R-->>S: reply {"id":"c7","ok":true,"data":{...}}
    S-->>C: reply
    R->>Reg: emit message.created to the channel members
    Reg-->>C: {"event":"message.created","data":{...}}
```

### Sessions

```mermaid
sequenceDiagram
    participant C as Client
    participant A as AuthService
    participant DB as SQLite

    C->>A: auth.login {name, password, device}
    A->>DB: load the Argon2id hash, verify
    A->>DB: store BLAKE2b(token), expiry in 30 days
    A-->>C: {token, user}
    Note over C: keeps the token only (SecureStore on mobile,<br/>localStorage on the web when "stay signed in" is on)
    C->>A: auth.resume {token} after each reconnection
    A->>DB: look up the hash, slide the expiry
    A-->>C: {user} or UNAUTHORIZED
    C->>A: auth.logout
    A->>DB: delete the session
```

## Data model

```mermaid
erDiagram
    users ||--o{ sessions : "signs in with"
    users ||--o{ servers : owns
    servers ||--o{ server_members : has
    users ||--o{ server_members : "belongs to"
    servers ||--o{ channels : contains
    channels ||--o{ channel_members : "dm members"
    users ||--o{ channel_members : ""
    channels ||--o{ messages : holds
    users ||--o{ messages : writes
    servers ||--o{ invites : "invited by"

    users {
        int id PK
        text name UK
        text password_hash
        text created_at
    }
    sessions {
        text token_hash PK
        int user_id FK
        text expires_at
        text device
    }
    servers {
        int id PK
        text name
        int owner_id FK
    }
    server_members {
        int server_id PK
        int user_id PK
        text role "owner, admin or member"
    }
    channels {
        int id PK
        int server_id FK "NULL for direct messages"
        text kind "text, voice or dm"
        text name
    }
    channel_members {
        int channel_id PK
        int user_id PK
        int last_read_message_id
    }
    messages {
        int id PK
        int channel_id FK
        int author_id FK
        text content
        text edited_at
        text deleted_at
    }
    invites {
        text code PK
        int server_id FK
        text expires_at
        int max_uses
        int uses
    }
```

The schema lives in [backend/migrations/](../backend/migrations/). The server applies the missing migrations on start-up and tracks the version with `PRAGMA user_version`.

## Client

| Folder | Content |
|---|---|
| `app/` | expo-router routes: `(auth)` for login and registration, `(tabs)` for Home, Chats, Profile and Settings, plus the help and notification screens. |
| `components/` | Shared UI (`ui.tsx`), the login and registration form, the connection banner. |
| `lib/` | Protocol types and frame encoding, the WebSocket client (request ids, timeouts, reconnection with backoff), storage, configuration, translations. |
| `store/` | The zustand store (session, data, notifications, preferences) and the pure reducers that apply server events. |

The client keeps every channel's messages in memory, loads 50 at a time, and loads older pages when the user scrolls up. Server events update the store through `applyEvent`. The reducers are covered by unit tests.
