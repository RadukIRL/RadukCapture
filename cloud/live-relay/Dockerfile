# Cloud Run builds this with `gcloud run deploy --source .` (setup.sh).
#
# Stage 1 (2026-12-27): the Telemetry deck renderer, compiled from the
# app's own deck code (deck/core is src/core, kept identical by
# tools/deck_sync.py --check), so the live page's panels are the app's.
FROM node:22-bookworm AS deck
WORKDIR /deck
COPY deck/ ./
RUN g++ -std=c++17 -O2 -static-libstdc++ -static-libgcc -o render render.cpp

FROM node:22-bookworm-slim
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci --omit=dev
COPY server.js ./
COPY public ./public
COPY --from=deck /deck/render ./deck/render
ENV NODE_ENV=production
USER node
CMD ["node", "server.js"]
