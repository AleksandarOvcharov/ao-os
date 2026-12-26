# Network

AO OS has its own network stack: Ethernet, ARP, IPv4, IPv6, ICMP, UDP, TCP, DHCP, DNS, HTTP and TLS, all in `kernel/net/`.

- [Using it](#using-it)
- [Settings](#settings)
- [Firewall](#firewall)
- [Reaching AO OS from outside QEMU](#reaching-ao-os-from-outside-qemu)
- [HTTPS and TLS](#https-and-tls)
- [Limits](#limits)

How programs use the network is in [PROGRAMMING.md](PROGRAMMING.md#the-network).

## Using it

The network sets itself up at the start: IPv4 from DHCP and IPv6 from the router.

```
netconf                                  show the addresses
ping example.com
nslookup example.com
wget https://example.com page.html
browser example.com                      a page as text
```

If a name has an IPv6 and an IPv4 address, IPv6 is tried first when the computer has a global one. If that does not answer
within 3 seconds, the other is tried.

## Settings

`netconf` shows what is set, and root can change it. It works at once and stays after a restart:

```
netconf ip 192.168.1.5/24 192.168.1.1   a fixed address and gateway
netconf dns 1.1.1.1                     another DNS server
netconf ip6 off                         no IPv6
netconf ip dhcp                         automatic again; also "dns auto" and "ip6 auto"
```

The settings are in `/etc/network.cfg`, one per line without the word `netconf`:

```
ip 192.168.1.5/24 192.168.1.1
dns 1.1.1.1
```

After editing the file, run `netconf reload`. Lines with `#` are comments, but `netconf` does not keep them when it changes
something. A file with a mistake is not used, and the network then sets itself up.

- With a fixed address there is no DHCP, so no DNS server comes from it: set one too.
- Without a gateway only the local network can be reached.
- Nothing checks whether another computer has the fixed address already.
- Open connections do not move to a new address.

## Firewall

Without rules everything may come in and go out. What comes in still needs a program that listens.

```
firewall                                               show the rules
firewall add deny in                                   nothing from outside
firewall add 1 allow in tcp port 80 from 10.0.2.0/24   but the web server, for this network; before rule 1
firewall add deny out udp to 192.0.2.7
firewall del 2
```

A rule has this form:

```
allow|deny  in|out  [tcp|udp|ping]  [port N[-M]]  [from|to ADDRESS[/BITS]]
```

- **The first rule that fits decides**, so the order matters.
- The port is this computer's for `in` and the other side's for `out`.
- Answers to what this computer started always come in. After `deny in`, web pages still load.
- A new rule is for new connections. Open ones go on.
- What is refused gets no answer.
- ARP, neighbor discovery, router messages and DHCP always pass.
- `deny out` also stops looking up names, unless `allow out udp port 53` stands before it.

The rules are in `/etc/firewall.cfg`; `firewall reload` reads the file again. **If the file has a mistake, nothing comes in**
until it is right. The rules are for the whole computer. What a single program may do is in its
[rights](PROGRAMMING.md#rights).

## Reaching AO OS from outside QEMU

QEMU hides AO OS behind its own network. To open the web server from the host's browser, forward a port:

```bash
qemu-system-x86_64 -drive file=ao-os.iso,format=raw -m 64 \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:8080-:80 -device ne2k_pci,netdev=n0
```

Start `httpd.aob &` in AO OS ([how to get it there](PROGRAMMING.md#your-first-program)) and open `http://127.0.0.1:8080/`.

The other way round, the host is at `10.0.2.2` inside AO OS.

## HTTPS and TLS

`wget`, `browser` and programs speak TLS 1.3 and TLS 1.2:

| Part | What is supported |
|------|-------------------|
| Key exchange | X25519, P-256; in TLS 1.2 also P-384 |
| Encryption | AES-GCM, ChaCha20-Poly1305 |
| Certificates | RSA and ECDSA, checked against the built-in root authorities, the host's name and the date |
| Resumption | tickets, with new keys (TLS 1.3) or extended master secret (TLS 1.2) |

**Know its limits before you trust it with something important:**

- It was written for this project and nobody has audited it.
- Revoked certificates are not recognized. Certificates with name constraints are refused.
- The date comes from the computer's clock, read as UTC. A wrong clock makes good certificates fail.
- Servers with only older versions, CBC ciphers or RSA key exchange are refused, and so is a TLS 1.3 server that accepts only P-384.
- There are no client certificates and no early data.
- Random numbers come from `RDSEED` or `RDRAND` if the processor has them, and from timing, through a ChaCha20 generator.
  Without either (as with QEMU's default processor) their strength rests on timing alone. If the clock shows no jitter,
  HTTPS is refused.

Each program has its own sessions, only in memory. They end with it, and after 7 days at most the certificate is checked
again.

The root authorities are in `kernel/net/tls/roots.c`. To renew them from Mozilla's list:

```bash
python tools/gen-roots.py /path/to/ca-bundle.crt
```

## Limits

- One network card: NE2000 (`ne2k_pci`) or virtio (`virtio-net-pci`). No drivers for real cards or Wi-Fi.
- At once, for the whole computer: 64 TCP connections, 4 listening ports, 8 UDP sockets, 16 TLS connections.
- UDP datagrams have at most 1472 bytes, or 1232 to an IPv6 address. There are no IP fragments.
- IPv6 addresses come from the router (SLAAC), are random, and are new at each start. No DHCPv6, no fixed IPv6 address,
  and one router at a time.
- TCP over IPv6 sends at most 1220 bytes in a packet, which every path carries.
