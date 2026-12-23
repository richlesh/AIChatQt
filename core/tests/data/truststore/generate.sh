#!/bin/sh
# Regenerates the keystore fixtures. Tests do not need keytool; only run this to refresh. Password: changeit
set -e
cd "$(dirname "$0")"
rm -f *.jks *.jceks *.p12 *.der *.csr *.pem
P=changeit
D="-keyalg RSA -keysize 2048 -validity 36500"
# the CA (self-signed, can sign) and an unrelated second root
keytool -genkeypair -alias ca $D -dname "CN=AIChat Test CA" -ext bc:c -keystore ca-full.p12 -storepass $P -keypass $P
keytool -exportcert -alias ca -keystore ca-full.p12 -storepass $P -file ca.der
keytool -genkeypair -alias other $D -dname "CN=AIChat Other Root" -ext bc:c -keystore other-full.p12 -storepass $P -keypass $P
keytool -exportcert -alias other -keystore other-full.p12 -storepass $P -file other.der
# a private-key-only identity (not trusted): its cert is exported too
keytool -genkeypair -alias mykey $D -dname "CN=AIChat Key Entry" -keystore key-full.p12 -storepass $P -keypass $P
keytool -exportcert -alias mykey -keystore key-full.p12 -storepass $P -file key.der
# leaf for 127.0.0.1 signed by the CA
keytool -genkeypair -alias leaf $D -dname "CN=localhost" -ext san=ip:127.0.0.1,dns:localhost -keystore server.p12 -storepass $P -keypass $P
keytool -certreq -alias leaf -keystore server.p12 -storepass $P -file leaf.csr
keytool -gencert -alias ca -keystore ca-full.p12 -storepass $P -infile leaf.csr -outfile leaf-signed.pem -ext san=ip:127.0.0.1,dns:localhost -validity 36500 -rfc
keytool -exportcert -alias ca -keystore ca-full.p12 -storepass $P -rfc -file ca.pem
cat ca.pem >> leaf-signed.pem
keytool -importcert -alias leaf -keystore server.p12 -storepass $P -file leaf-signed.pem -noprompt
rm -f leaf.csr leaf-signed.pem ca.pem
# trust stores
for t in jks jceks; do
  for a in ca other; do
    keytool -importcert -alias $a -file $a.der -keystore trust.$t -storetype $t -storepass $P -noprompt
  done
done
for a in ca other; do
  keytool -importcert -alias $a -file $a.der -keystore trust.p12 -storetype PKCS12 -storepass $P -noprompt
  keytool -J-Dkeystore.pkcs12.certProtectionAlgorithm=NONE -J-Dkeystore.pkcs12.macAlgorithm=NONE \
    -importcert -alias $a -file $a.der -keystore trust-plain.p12 -storetype PKCS12 -storepass $P -noprompt
done
# mixed: one private key entry (with chain) + one trusted cert
for t in jks jceks; do
  keytool -importkeystore -srckeystore key-full.p12 -srcstorepass $P -destkeystore mixed.$t -deststoretype $t -deststorepass $P -destkeypass $P -noprompt
  keytool -importcert -alias ca -file ca.der -keystore mixed.$t -storetype $t -storepass $P -noprompt
done
keytool -importkeystore -srckeystore key-full.p12 -srcstorepass $P -destkeystore mixed.p12 -deststoretype PKCS12 -deststorepass $P -noprompt
keytool -importcert -alias ca -file ca.der -keystore mixed.p12 -storetype PKCS12 -storepass $P -noprompt
# JCEKS secret key entry (stored as a serialized SealedObject) next to a trusted cert
keytool -genseckey -alias secret -keyalg AES -keysize 256 -keystore secret.jceks -storetype JCEKS -storepass $P -keypass $P
keytool -importcert -alias ca -file ca.der -keystore secret.jceks -storetype JCEKS -storepass $P -noprompt
keytool -genseckey -alias secret2 -keyalg DESede -keystore secret.jceks -storetype JCEKS -storepass $P -keypass $P
rm -f ca-full.p12 other-full.p12 key-full.p12
