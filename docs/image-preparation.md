# Local image preparation

## Scope and ownership

The shared App/Web editor owns image decoding, framing and style processing. The NOTE4 still stores the existing embedded `image.src` plus the existing packed card frame; no new firmware document fields, cloud service or original-photo persistence are introduced. Adding an image or selecting an existing image opens the same component. A blank-card template supports photo layouts.

PNG/JPEG/WebP input is limited to 20 MiB and 40 million decoded pixels. Browser `createImageBitmap` applies source orientation; the temporary working source is bounded to 1600 pixels on the long edge. Oversized or undecodable images are rejected with an inline message; no component is committed until Apply. Cancel and Escape leave the card unchanged and discard the temporary source. The original survives adjustments inside this panel only; reopening starts from the saved processed image, and the UI explains how to choose the original again.

## Processing contract

1. Fit without distortion using contain (white letterbox) or cover. Apply focal position, zoom, quarter-turn rotation and horizontal flip. New images can occupy 400×300 or 200×150; existing images retain their component dimensions.
2. Composite alpha onto white; convert to luminance; optionally stretch 1st/99th percentile levels. Apply brightness and contrast.
3. Select serpentine Floyd–Steinberg binary diffusion (photo), 4×4 Bayer ordered dithering (retro), binary threshold (ink), thresholded Sobel contours (outline), or the panel's sixteen grayscale levels. Optional inversion is last.
4. Show those exact processed pixels and encode a PNG with grayscale bit depth 1 or 4. One stored DEFLATE block plus CRC/Adler checksums gives a deterministic worst-case bound below 81 KB base64 at 400×300, within the existing 180000-character per-image contract. No EXIF or source filename is emitted. The packed card renderer remains the final authority for preview/save.

Binary output preserves exact black and white through the card's existing threshold/dither controls. Gray output explicitly switches the card to gray; cards containing a clock disable that style because the existing clock contract requires black and white. Temporary UI state is not an additional persisted authority. Card/document size limits remain unchanged.

## Sources and verification

Processing patterns follow the public algorithms described by [ImageMagick's quantization guide](https://usage.imagemagick.org/quantize/). Browser decode/orientation semantics: [MDN createImageBitmap](https://developer.mozilla.org/en-US/docs/Web/API/Window/createImageBitmap). Encoding follows [W3C PNG](https://www.w3.org/TR/png-3/). No code from those pages is embedded.

Tests cover alpha compositing, palette limits, midtone coverage, flat and edge behavior, crop geometry and decoding the PNG zlib stream using an independent standard-library inflater. Browser acceptance must separately exercise PNG decoding, every style, mobile layout, cancel/apply, editing/replacing, invalid input, gray/clock gating and save/reread. Screen appearance remains physical acceptance.
