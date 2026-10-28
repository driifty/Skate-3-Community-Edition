#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepare the verified public Lua5.1.5 dependency inside ignored private/."""
import argparse
import hashlib
import io
from pathlib import Path
import tarfile
import urllib.request


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out',type=Path,default=Path('private/third-party'))
    a=p.parse_args();repo=Path(__file__).resolve().parents[2];root=a.out.resolve()
    assert root.is_relative_to(repo/'private')
    data=urllib.request.urlopen('https://www.lua.org/ftp/lua-5.1.5.tar.gz',timeout=30).read()
    assert hashlib.sha256(data).hexdigest()=='2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333'
    records=[]
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for item in archive.getmembers():
            if not item.isfile():continue
            target=(root/item.name).resolve();assert target.is_relative_to(root)
            payload=archive.extractfile(item).read()
            if target.exists():assert target.read_bytes()==payload,('Existing dependency differs; refusing overwrite',target)
            records.append((target,payload))
    for target,payload in records:
        if not target.exists():target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(payload)
    print(f'PASS: Lua5.1.5 SHA256 and {len(records)} files verified, original COPYRIGHT retained.')


if __name__=='__main__':main()
