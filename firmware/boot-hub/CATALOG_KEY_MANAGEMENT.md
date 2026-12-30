# BOOT HUB catalog signing keys

This procedure provisions the **catalog trust key only**. It does not provision
ESP32 Secure Boot v2, eFuses, or the bootloader's signed-application key. Those
are a separate hardware security ceremony and must use a separate key pair.

## Key roles

- `catalog-private.pem` is the RSA-3072 private signing key. It signs the
  exact catalog JSON bytes. Keep it offline in encrypted storage. Never commit
  it, upload it to GitHub, send it in chat, or copy it to the radio.
- `catalog-public.pem` is the matching public key. It is safe to distribute
  and is the only half that may be embedded in BOOT HUB.
- The SHA-256 fingerprint of the DER-encoded public key must be recorded and
  verified out-of-band before provisioning firmware. The current keygen tool
  does not create a fingerprint file automatically.

The device verifier accepts RSA keys of at least 3072 bits and verifies
SHA-256 with the Mbed TLS RSA PKCS#1 v1.5 verifier. The existing
`tools/boot-hub/sign_catalog.py` tool produces RSA-3072 keys and an OpenSSL
SHA-256/RSA signature compatible with that verifier. It also refuses weak RSA
keys, malformed catalog JSON, duplicate JSON keys, and non-positive catalog
sequence values.
The catalog signature authenticates the catalog and its package digests. It
does not replace ESP-IDF signed-app verification for executable images.

## Windows setup

1. Install a maintained OpenSSL 3.x distribution and add its `bin` directory
   to `PATH`.
2. Open PowerShell in the repository directory.
3. Choose a destination outside the repository, preferably an encrypted
   removable drive or an encrypted user-only folder, then run:

   ```powershell
   python tools/boot-hub/sign_catalog.py keygen --private-key "$env:USERPROFILE\Documents\AMIR-BOOT-HUB-KEYS\catalog-private.pem" --public-key "$env:USERPROFILE\Documents\AMIR-BOOT-HUB-KEYS\catalog-public.pem"
   ```

4. OpenSSL prompts for a strong passphrase to encrypt the private key with
   AES-256-CBC. Enter it interactively; do not put it in command arguments,
   scripts, or shell history.
5. Make at least two protected backups of the private key and passphrase,
   stored separately. Losing this key means future catalogs signed by a new
   key require an intentional trust-root rotation.

The existing tool refuses to overwrite existing key files. If keys already
exist, stop and recover the original trust root instead of generating a
replacement.

Record the public-key fingerprint on the offline signing workstation:

```powershell
openssl pkey -pubin -in "$env:USERPROFILE\Documents\AMIR-BOOT-HUB-KEYS\catalog-public.pem" -outform DER | openssl dgst -sha256
```

Compare this value through a separate trusted channel before provisioning.

## Sign and verify a release catalog

Sign the exact file that will be published, without reformatting it afterward:

```powershell
python tools/boot-hub/sign_catalog.py sign --private-key "$env:USERPROFILE\Documents\AMIR-BOOT-HUB-KEYS\catalog-private.pem" --catalog boot-hub/catalog.json --signature boot-hub/catalog.json.sig

python tools/boot-hub/sign_catalog.py verify --public-key "$env:USERPROFILE\Documents\AMIR-BOOT-HUB-KEYS\catalog-public.pem" --catalog boot-hub/catalog.json --signature boot-hub/catalog.json.sig
```

The detached signature is binary. Publish the catalog and its `.sig` file
together. The device transport retrieves the signature from the catalog URL
with `.sig` appended.

## Firmware provisioning is a separate approval gate

Do not place a newly generated public key into the firmware automatically.
Before provisioning, the owner must review and confirm the fingerprint and
approve a trust-root change. The current menuconfig string is only a
configuration seam; the production trust root has not been provisioned.
Likewise, do not enable Secure Boot, burn eFuses, change the receiver
partition table, or enable Direct project execution as part of this key
generation procedure.

## Key separation

| Purpose | Key material | Location |
|---|---|---|
| Catalog authenticity | RSA-3072 private/public pair | Private offline; public in manager firmware after fingerprint approval |
| ESP32 Secure Boot v2 | Separate ESP-IDF RSA-3072 signing key | Private offline; public-key digest provisioned to eFuse only during an approved hardware ceremony |
| Project image integrity | SHA-256 digest authenticated by the signed catalog | Catalog and device registry |

The catalog key must never be reused as the Secure Boot signing key.
