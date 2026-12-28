// Delivery fixture for the upstream Linux ARM64 static bundle.
if (thorn.platform !== "linux-arm64") throw new Error("requires linux-arm64")
export default thorn.unpack({
  name: "docker",
  version: "29.10.1",
  platform: "linux-arm64",
  archives: [{
    url: "https://download.docker.com/linux/static/stable/aarch64/docker-29.10.1.tgz",
    sha256: "a38c8a9ef6d17bce07499bfd3a3688542274769dc3b4f75c06ea2705fe65053e",
    prefix: "*",
  }],
})
