// Delivery fixture only: preserve the upstream executable's appended archive.
// The digest is the same pin as tools/guestbuilder.blood's runtime control.
if (thorn.platform !== "linux-arm64") throw new Error("requires linux-arm64")
export default thorn.build({
  name: "k3s",
  version: "1.37.4+k3s1",
  runsOn: "darwin-arm64",
  source: {
    url: "https://github.com/k3s-io/k3s/releases/download/v1.37.4%2Bk3s1/k3s-arm64",
    sha256: "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0",
    file: "k3s",
  },
  script: `mkdir -p "$out/bin"
           cp k3s "$out/bin/k3s"
           chmod 755 "$out/bin/k3s"`,
})
