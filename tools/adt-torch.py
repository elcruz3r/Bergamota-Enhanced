#!/usr/bin/env python3
"""Add /product/camera with only the property `flash` to an existing Apple Device Tree.

  adt-torch.py IN.adt OUT.adt

iOS 18's MobileGestalt answers "camera-flash" from the presence of that property (libMobileGestalt +0x12f40), and the
Torch button of Control Center asks it (tools/bergamotanet/torch-install.sh, xnu patch 1194). An existing camera node is
left alone: the tool stops. The phandle is one above the highest in the tree.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import adt  # noqa: E402


def walk(n):
    yield n
    for c in n.children:
        yield from walk(c)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    root, _ = adt.parse(adt.load(sys.argv[1]))
    product = next((c for c in root.children if c.name == 'product'), None)
    if product is None or any(c.name == 'camera' for c in product.children):
        raise SystemExit('%s: no /product, or it already has a camera' % sys.argv[1])
    top = max(struct.unpack('<I', n.prop('AAPL,phandle'))[0] for n in walk(root) if n.prop('AAPL,phandle'))
    node = adt.Node()
    node.props = [('name', 0, b'camera\0'), ('AAPL,phandle', 0, struct.pack('<I', top + 1)), ('flash', 0, struct.pack('<I', 1))]
    product.children.append(node)
    open(sys.argv[2], 'wb').write(adt.serialize(root))
    print('%s: /product/camera (phandle %d, flash)' % (sys.argv[2], top + 1))


if __name__ == '__main__':
    main()
