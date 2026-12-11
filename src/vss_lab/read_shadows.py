#!/usr/bin/env python3
# read_shadows.py - read one file from every VSS store of a mounted image, without FUSE.
#
# For when the packaged vshadowmount lacks FUSE (seen on arm64 Kali's libvshadow-utils):
# open each shadow store with pyvshadow (libvshadow) and parse its NTFS with pytsk3
# (The Sleuth Kit). Also reads the current (live) volume. Lab use only.
#
# Install: sudo apt-get install -y python3-libvshadow
#          pip3 install --break-system-packages pytsk3
#          (if running under sudo, pass PYTHONPATH to the user site-packages)
#
# Usage  : sudo python3 read_shadows.py <volume> <path-in-volume>
#   <volume>        : an NTFS volume image, e.g. an ewfmount'd logical drive (/mnt/ewf/ewf1)
#   <path-in-volume>: forward-slash path inside the volume
# Example: sudo python3 read_shadows.py /mnt/ewf/ewf1 /vss_demo/testfile.txt
import sys
import pyvshadow
import pytsk3


class StoreImg(pytsk3.Img_Info):
    """Expose a pyvshadow store (a reconstructed volume) as a pytsk3 image."""
    def __init__(self, store):
        self._s = store
        super().__init__(url="", type=pytsk3.TSK_IMG_TYPE_EXTERNAL)

    def read(self, offset, size):
        self._s.seek(offset)
        return self._s.read(size)

    def get_size(self):
        return self._s.get_size()


def cat(fs, path):
    f = fs.open(path)
    return f.read_random(0, f.info.meta.size)


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: read_shadows.py <volume> <path-in-volume>")
    vol_path, file_path = sys.argv[1], sys.argv[2]

    v = pyvshadow.volume()
    v.open(vol_path)
    for i in range(v.number_of_stores):
        fs = pytsk3.FS_Info(StoreImg(v.get_store(i)))
        try:
            print("Store %d: %r" % (i + 1, cat(fs, file_path).decode("utf-8", "replace").strip()))
        except Exception:
            print("Store %d: (not found)" % (i + 1))

    try:
        fs = pytsk3.FS_Info(pytsk3.Img_Info(vol_path))
        print("Current: %r" % cat(fs, file_path).decode("utf-8", "replace").strip())
    except Exception:
        print("Current: (not found)")


if __name__ == "__main__":
    main()
