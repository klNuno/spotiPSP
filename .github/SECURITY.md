# Security

## Report a problem

Use [a private report](https://github.com/klNuno/spotiPSP/security/advisories/new)
rather than an issue. Only the latest release gets fixes.

## What spotiPSP touches

- `authBlob.json`, beside the program, opens your Spotify account without a
  password. It is not encrypted: whoever holds the memory stick holds it. A way
  to read it from elsewhere, or to find it in a log or in the package, is worth
  a report.
- It talks to Spotify, and to GitHub once per start for the address of the latest
  release. Every HTTPS connection checks the certificate and the name of the
  server. A way around that check is worth a report.
- While the sign-in screen is open, ten minutes at most, it answers on the local
  network so that a phone can find it, and takes the account that the first
  device sends. A device there that crashes it, or that reads the account another
  one sends, is worth a report.
- It decodes sound, pictures and text that come from the network. A file that
  makes it write outside its memory is worth a report.

## If you lost the memory stick

Sign out everywhere from [your account page](https://www.spotify.com/account/)
and change your password.
