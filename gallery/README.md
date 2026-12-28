# Gallery

Images captured with RadukCapture under the sky, newest first. Each one is a
real capture from the owner's rig, not the emulator, with what it was taken
on and how it was processed.

RadukCapture is a hobby project, written by an amateur astrophotographer with
Claude's help over about nine months of development. These pictures are what
that work has produced so far.

| Image | Target | Date (UT) |
|---|---|---|
| [Jupiter and the Great Red Spot](#jupiter-and-the-great-red-spot-2026-12-12) | Jupiter | 2026-12-12 11:07.7 |

---

## Jupiter and the Great Red Spot, 2026-12-12

![Jupiter with the Great Red Spot, 2026-12-12 11:07.7 UT, captured with RadukCapture](images/2026-12-12_jupiter_great-red-spot.png)

| | |
|---|---|
| **Target** | Jupiter, with the Great Red Spot on the disk |
| **Date and time** | 2026-12-12, 11:07.7 UT (4:07 AM MST), mid-capture |
| **Location** | Arizona, USA |
| **Telescope** | Celestron NexStar 8SE (203 mm SCT, 2032 mm nominal, f/10), Celestron T-Adapter #93644 |
| **Camera** | ZWO ASI678MC |
| **Focuser** | ZWO EAF |
| **Capture** | RadukCapture, 640x480 ROI, 16-bit SER |
| **Stacking** | AutoStakkert |
| **Sharpening** | waveSharp |

One run from the night of 2026-12-11/12, when RadukCapture recorded 55
Jupiter runs through a full Great Red Spot transit.

---

## Adding an image

Images now go to the gallery on [radukcapture.com/gallery](https://radukcapture.com/gallery),
published from Elminster with one command (bucket and setup: `cloud/storage/`):

```
python tools\cloud_publish.py gallery D:\Stacks\IMAGE.png --title "..." --target Jupiter --date-ut 2026-12-12T11:07:42Z --roi 640x480 --bits 16 --astrobin https://app.astrobin.com/i/...
```

It makes a web copy and a thumbnail, strips every copy of metadata, stops if
any location data survives, uploads them and adds the image to the page's
list. `--remove ID` takes one off the list. This page keeps the images that
were here before the site's gallery existed.
