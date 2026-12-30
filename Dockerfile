# Build with "make image-data" on Linux x86-64 before the Fly deployment.
# Only a static binary and private simulation tables enter the runtime.
FROM scratch
WORKDIR /game
COPY build/server-static /game/server
COPY build/assets/warehouse.txt build/assets/navigation.txt build/assets/cover.txt /game/assets/
COPY build/assets/hit-nodes/ /game/assets/hit-nodes/
COPY build/assets/maps/ /game/assets/maps/
COPY build/objectives/3Supply.txt /game/objectives/3Supply.txt
USER 65532:65532
EXPOSE 7450
ENTRYPOINT ["/game/server", "--bind", "0.0.0.0", "--bomb-sites", "objectives"]
