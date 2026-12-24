#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=../build-panel
mkdir -p "$out"
go test ./...
CGO_ENABLED=0 GOOS=linux GOARCH=arm64 go build -trimpath -ldflags="-s -w" -o "$out/agitator" .
version=$(shasum -a 256 "$out/agitator" | cut -c1-12)
image=lab-agitator:$version
cp Dockerfile "$out/"
echo '*
!agitator
!Dockerfile' > "$out/.dockerignore"
docker build --platform linux/arm64 -t "$image" "$out"
docker save "$image" -o "$out/panel.tar"
gzip -f "$out/panel.tar"
echo "$image" > "$out/image.txt"
