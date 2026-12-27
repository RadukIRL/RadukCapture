# Cloud Run builds this with `gcloud run deploy --source .` (setup.sh).
FROM node:22-slim
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci --omit=dev
COPY server.js ./
COPY public ./public
ENV NODE_ENV=production
USER node
CMD ["node", "server.js"]
