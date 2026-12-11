# syntax=docker/dockerfile:1

# ---- Build: static web export -----------------------------------------------
FROM node:24-alpine AS build

RUN corepack enable

WORKDIR /app
COPY package.json pnpm-lock.yaml pnpm-workspace.yaml ./
RUN pnpm install --frozen-lockfile

COPY . .

# Server URL baked into the bundle. The default "/ws" goes through the nginx
# proxy below, on the same origin as the page (wss:// behind HTTPS).
ARG EXPO_PUBLIC_WS_URL="/ws"
ENV EXPO_PUBLIC_WS_URL=${EXPO_PUBLIC_WS_URL}

RUN pnpm build:web

# ---- Runtime: nginx ---------------------------------------------------------
FROM nginx:1.29-alpine

# Address of the Relay server that /ws is proxied to.
ENV RELAY_BACKEND=backend:8080
# Let the nginx entrypoint fill NGINX_LOCAL_RESOLVERS from /etc/resolv.conf.
ENV NGINX_ENTRYPOINT_LOCAL_RESOLVERS=1
COPY nginx.conf.template /etc/nginx/templates/default.conf.template
COPY --from=build /app/dist /usr/share/nginx/html

EXPOSE 80

HEALTHCHECK --interval=10s --timeout=3s --start-period=5s --retries=3 \
    CMD wget -q -O /dev/null http://127.0.0.1/ || exit 1
