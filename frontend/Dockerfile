# syntax=docker/dockerfile:1

# ---- Build: static web export -----------------------------------------------
FROM node:24-alpine AS build

RUN corepack enable

WORKDIR /app
COPY package.json pnpm-lock.yaml pnpm-workspace.yaml ./
RUN pnpm install --frozen-lockfile

COPY . .

# Optional: bake a fixed server URL into the bundle (otherwise the page
# connects to ws://<page host>:8080).
ARG EXPO_PUBLIC_WS_URL=""
ENV EXPO_PUBLIC_WS_URL=${EXPO_PUBLIC_WS_URL}

RUN pnpm build:web

# ---- Runtime: nginx ---------------------------------------------------------
FROM nginx:1.29-alpine

COPY nginx.conf /etc/nginx/conf.d/default.conf
COPY --from=build /app/dist /usr/share/nginx/html

EXPOSE 80

HEALTHCHECK --interval=10s --timeout=3s --start-period=5s --retries=3 \
    CMD wget -q -O /dev/null http://127.0.0.1/ || exit 1
