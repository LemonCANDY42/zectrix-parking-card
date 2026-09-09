#!/usr/bin/env python3
"""Create a private NOTE4 CA and device TLS material outside the repository."""
import argparse
import os
from pathlib import Path
import plistlib
import subprocess
import uuid

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('directory', type=Path)
a = p.parse_args()
os.umask(0o077)
a.directory.mkdir(parents=True, exist_ok=False)
d = a.directory.resolve()
openssl = '/opt/homebrew/opt/openssl@3/bin/openssl'
def run(*args):
    subprocess.run([openssl, *args], cwd=d, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
(d/'root.cnf').write_text('''[req]
prompt=no
distinguished_name=dn
x509_extensions=ext
[dn]
CN=NOTE4 Local Root
[ext]
basicConstraints=critical,CA:true,pathlen:0
keyUsage=critical,keyCertSign,cRLSign
subjectKeyIdentifier=hash
nameConstraints=critical,permitted;DNS:note4.local,permitted;IP:192.168.4.1/255.255.255.255
''')
run('req','-x509','-newkey','ec','-pkeyopt','ec_paramgen_curve:P-256','-nodes','-sha256','-days','1825','-config','root.cnf','-keyout','root.key','-out','root.pem')
run('req','-new','-newkey','ec','-pkeyopt','ec_paramgen_curve:P-256','-nodes','-subj','/CN=note4.local','-keyout','server.key','-out','server.csr')
(d/'server.ext').write_text('''basicConstraints=critical,CA:false
keyUsage=critical,digitalSignature
extendedKeyUsage=serverAuth
subjectAltName=DNS:note4.local,IP:192.168.4.1
subjectKeyIdentifier=hash
authorityKeyIdentifier=keyid,issuer
''')
run('x509','-req','-in','server.csr','-CA','root.pem','-CAkey','root.key','-CAcreateserial','-days','365','-sha256','-extfile','server.ext','-out','server.pem')
run('x509','-in','root.pem','-outform','DER','-out','root.cer')
run('verify','-CAfile','root.pem','-verify_hostname','note4.local','server.pem')
profile = dict(PayloadType='Configuration', PayloadVersion=1, PayloadIdentifier='local.note4.trust', PayloadUUID=str(uuid.uuid4()), PayloadDisplayName='NOTE4 Local HTTPS', PayloadDescription='Trust the local NOTE4 device HTTPS certificate.', PayloadContent=[dict(PayloadType='com.apple.security.root', PayloadVersion=1, PayloadIdentifier='local.note4.trust.root', PayloadUUID=str(uuid.uuid4()), PayloadDisplayName='NOTE4 Local Root', PayloadContent=(d/'root.cer').read_bytes())])
(d/'note4.mobileconfig').write_bytes(plistlib.dumps(profile))
print('Created NOTE4 TLS material in the requested private directory.')
