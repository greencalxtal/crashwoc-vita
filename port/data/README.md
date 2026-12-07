# CA roots for the update check

`cacert.pem` holds the root certificates the update check trusts, taken from
the Mozilla CA bundle published by the curl project
(<https://curl.se/ca/cacert.pem>, copied 2026-12-07):

- USERTrust ECC / RSA Certification Authority (Sectigo, github.com)
- ISRG Root X1 / X2 (Let's Encrypt, the release assets host)
- DigiCert Global Root G2
- Sectigo Public Server Authentication Root E46

Only these few are shipped: the 189 KB full bundle makes the OpenSSL build in
VitaSDK run out of memory while loading the trust anchors (`curl 77`). If a
release host moves to another CA, add its root here.

The game links `libcurl` with its own OpenSSL, so it does not use the
console's certificate store (`SceSsl` stops below TLS 1.2 and GitHub requires
TLS 1.2). `port/src/port_update.c` passes this file to `CURLOPT_CAINFO` as
`app0:cacert.pem`.

Refresh it by taking the needed roots from the current Mozilla bundle and
replacing the file; the VPK packs it automatically.
