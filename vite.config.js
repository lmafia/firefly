import { defineConfig } from "vite";

export default defineConfig({
  // Relative asset URLs so the same build works at localhost and at
  // https://<user>.github.io/firefly/.
  base: "./",
  server: {
    host: "127.0.0.1",
    port: 4173,
  },
  preview: {
    host: "127.0.0.1",
    port: 8080,
  },
  plugins: [
    {
      name: "hex-mime",
      configureServer(server) {
        server.middlewares.use((req, res, next) => {
          if (req.url?.endsWith(".hex")) {
            res.setHeader("Content-Type", "application/octet-stream");
          }
          next();
        });
      },
      configurePreviewServer(server) {
        server.middlewares.use((req, res, next) => {
          if (req.url?.endsWith(".hex")) {
            res.setHeader("Content-Type", "application/octet-stream");
          }
          next();
        });
      },
    },
  ],
});
