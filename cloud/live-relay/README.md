# Live view relay (LV1a)

One picture stream in from StarMachine, copies out to viewers, on Google
Cloud Run. The design is `docs/LIVE-VIEW-SPEC.md` (section 4); this is its
first phase.

```
StarMachine ──HTTPS POST /publish (token, one JPEG a second)──▶ relay ──WS /watch──▶ viewers
```

StarMachine only ever sends; it reads back a status code and a viewer
count. No port is opened at home. The relay keeps only the newest picture,
refuses any JPEG with a metadata segment (EXIF/XMP can carry a location),
caps viewers (25, and 3 per address), and closes any viewer that sends it
anything.

## Deploy (Cloud Shell)

```
git clone https://github.com/RadukIRL/RadukCapture.git
cd RadukCapture/cloud/live-relay
bash setup.sh
```

It prints the relay's address, the publish URL and how to read the two
secrets. It ends by publishing `test/fixtures/sample.jpg`, so opening the
viewer link within 15 seconds shows a test picture.

The page starts **private**: it needs `?key=` (the `live-viewer-key`
secret). `bash setup.sh --public` redeploys without the key. `bash
teardown.sh` removes everything it made.

If the deploy stops on a Cloud Build permission error, the project's build
service account lacks a role Google now asks for; the error names it.

## StarMachine

The publisher (RadukCapture, off at every start) needs two things:

- in `rig.ini`, `[Rig]`: `LivePublishUrl=https://<relay>/publish`
- the token in Windows Credential Manager, never in a file:
  `cmdkey /generic:RadukCapture/LiveView/relay /user:relay /pass:<token>`

## Test

```
npm ci && npm test
```
