"""Exercise the production gateway client through SSDP and IGD SOAP, entirely on IPv4 loopback."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import socket
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET

SERVICE = "urn:schemas-upnp-org:service:WANIPConnection:1"
ENVELOPE = "http://schemas.xmlsoap.org/soap/envelope/"


def tag(name):
    return name.rsplit("}", 1)[-1]


def envelope(body):
    return ('<?xml version="1.0"?><s:Envelope xmlns:s="' + ENVELOPE +
            '"><s:Body>' + body + '</s:Body></s:Envelope>').encode()


def run(exe, pc3=False, replacement=None, cleanup=None):
    entries, calls, errors = {}, [], []
    readbacks, writes, deletes = [], [], []
    # For each score, slots 0-2 are created here. Slots 3-4 already
    # contain a copy of the initial entry. The router returns the four selected fields.
    def row(original, score):
        values = dict(original)
        if not score & 1:
            values["NewInternalClient"] = socket.inet_ntoa(bytes((127, 0, 0, 2)))
        if not score & 2:
            values["NewInternalPort"] = "28774"
        if not score & 4:
            values["NewEnabled"] = "0"
        if not score & 8:
            values["NewPortMappingDescription"] = "Manual"
        return values

    game, control = 29101, 29102
    lost = game if cleanup == "lost-game" else control
    events, leases = [], []
    expires = {}
    fallback = {game, control} if cleanup in ("fallback", "finite-refused") else {control} if cleanup == "mixed" else set()
    base = 28771
    occupied = base + 2
    if pc3:
        for port in (28780, 28781):
            entries[port] = dict(NewInternalClient="127.0.0.2" if port == 28780 else "127.0.0.1",
                                 NewInternalPort="28772", NewEnabled="1",
                                 NewPortMappingDescription="Manual", NewLeaseDuration="0")

    class IGD(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def respond(self, status, data):
            if cleanup in ("header", "close-header"):
                header = b"<s:Header/>" if cleanup == "header" else b"<s:Header></s:Header>"
                data = data.replace(b"<s:Body>", header + b"<s:Body>")
            if cleanup == "lf":
                self.wfile.write(f"HTTP/1.1 {status} OK\nContent-Length: {len(data)}\nConnection: close\n\n".encode() + data)
                self.close_connection = True
                return
            self.send_response(status)
            self.send_header("Content-Type", 'text/xml; charset="utf-8"')
            if cleanup in ("close", "close-header"):
                self.close_connection = True
            else:
                self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            if cleanup in ("first-exit", "first-renew") and calls[-1] == "GetSpecificPortMappingEntry" and readbacks == [game, control]:
                data = data[:-1]
            self.wfile.write(data)

        def slow_address(self, data):
            # Same 390-byte response and split as the slow gateway replay.
            buf = (b'HTTP/1.1 200 OK\r\nContent-Type: text/xml; charset="utf-8"\r\nConnection: close\r\n'
                   b'cOnTeNt-LeNgTh:\t%d \r\n\r\n' % len(data)) + data
            assert len(buf) == 390
            self.wfile.write(buf[:-1])
            time.sleep(2.4 if cleanup == "stop-address" else 1.65)
            try:
                self.wfile.write(buf[-1:])
            except ConnectionError:
                if cleanup != "stop-address":
                    raise

        def do_GET(self):
            if self.path != "/igd.xml":
                self.send_error(404)
                return
            calls.append("description")
            device = "urn:schemas-upnp-org:device:"
            description = f"""<root xmlns="urn:schemas-upnp-org:device-1-0"><specVersion><major>1</major><minor>0</minor></specVersion>
<device><deviceType>{device}InternetGatewayDevice:1</deviceType><deviceList><device><deviceType>{device}WANDevice:1</deviceType>
<deviceList><device><deviceType>{device}WANConnectionDevice:1</deviceType><serviceList><service><serviceType>{SERVICE}</serviceType>
<serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>/control</controlURL><eventSubURL>/events</eventSubURL>
<SCPDURL>/wan.xml</SCPDURL></service></serviceList></device></deviceList></device></deviceList></device></root>"""
            self.respond(200, description.encode())

        def fault(self, code):
            self.respond(500, envelope('<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring>'
                '<detail><UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>' + str(code) +
                '</errorCode><errorDescription>Fixture</errorDescription></UPnPError></detail></s:Fault>'))

        def do_POST(self):
            try:
                assert self.path == "/control" and self.client_address[0] == "127.0.0.1"
                size = int(self.headers["Content-Length"])
                assert 0 < size <= 8192
                action = list(ET.fromstring(self.rfile.read(size)).find(f"{{{ENVELOPE}}}Body"))[0]
                name = tag(action.tag)
                assert self.headers["SOAPAction"].strip('"') == SERVICE + "#" + name
                args = {tag(e.tag): e.text or "" for e in action}
                calls.append(name)
                values = {}
                if name == "GetExternalIPAddress":
                    if cleanup in ("slow-address", "stop-address"):
                        ip = socket.inet_ntoa(bytes((8, 8, 8, 8)))  # SOAP field only.
                        self.slow_address(envelope(f'<u:{name}Response xmlns:u="{SERVICE}"><NewExternalIPAddress>'
                                                   f'{ip}</NewExternalIPAddress></u:{name}Response>'))
                        return
                    if cleanup:
                        address = socket.inet_ntoa(bytes([8] * 4))  # Data only, never a destination.
                        if cleanup == "cdata":
                            address = f"\n    <![CDATA[{address}]]>\n"
                        values = {"NewExternalIPAddress": address}
                    else:
                        values = {"NewExternalIPAddress": "203.0.113.101"}
                elif name == "GetGenericPortMappingEntry":
                    index = int(args["NewPortMappingIndex"])
                    if replacement == "restored":
                        assert index == 0
                        self.fault(713)
                        return
                    assert len(readbacks) == 7 and index in (0, 1, 2)
                    values = dict(entries[base + 4], NewExternalPort=str(base + 4),
                                  NewProtocol="TCP" if index == 0 else "UDP",
                                  NewRemoteHost="127.0.0.2" if index == 1 else "")
                else:
                    port = int(args["NewExternalPort"])
                    assert args["NewProtocol"] == "UDP" and not args["NewRemoteHost"]
                    if name == "GetSpecificPortMappingEntry":
                        events.append(("read", port))
                        if port not in entries:
                            self.fault(714)
                            return
                        values = dict(entries[port])
                        if cleanup:
                            readbacks.append(port)
                            count = readbacks.count(port)
                            if cleanup == "lease" and count >= 3:
                                self.close_connection = True
                                return
                            if port == control and count == 2:
                                if cleanup == "exit-fault":
                                    self.fault(501)
                                    return
                                if cleanup == "stall":
                                    time.sleep(2.4)
                                if cleanup in ("first-exit", "first-renew", "omitted"):
                                    entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="3600")
                                    values = dict(entries[port])
                                if cleanup == "interrupted":
                                    entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                    # Close before the new description arrives.
                                    self.send_response(200)
                                    self.send_header("Content-Length", "1024")
                                    self.end_headers()
                                    fields = "".join(f"<{k}>{v}</{k}>" for k, v in values.items())
                                    data = envelope(f'<u:{name}Response xmlns:u="{SERVICE}">{fields}</u:{name}Response>')
                                    self.wfile.write(data.split(b"<NewPortMappingDescription>")[0])
                                    self.close_connection = True
                                    return
                            if port == control and count == 1:
                                if cleanup == "omitted":
                                    del values["NewPortMappingDescription"]
                                if cleanup == "one-blank":
                                    values["NewPortMappingDescription"] = ""
                                if cleanup in ("cancel", "renew"):
                                    entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                if cleanup == "lost-retry":
                                    self.close_connection = True
                                    return
                        elif replacement and port == 29101:
                            readbacks.append(port)
                            if len(readbacks) == 2:
                                # Replace the lost entry before the next check. The
                                # enumeration case even copies the former label.
                                if replacement != "restored":
                                    entries[port]["NewPortMappingDescription"] = "Manual"
                                entries[port]["NewLeaseDuration"] = "0"
                                self.fault(401 if replacement == "restored" else 714)
                                return
                        elif pc3 and 29000 <= port < 29080:
                            score, slot = divmod(port - 29000, 5)
                            if slot == 0:
                                # Restore the original fields for a fresh removal lookup.
                                if port not in readbacks:
                                    readbacks.append(port)
                                    values = row(values, score)
                            else:
                                values = row(values, score)
                        elif pc3 and port in range(28776, 28780):
                            assert values["NewInternalPort"] == str(28772 + port % 2)
                            assert values["NewEnabled"] == "1"
                            values["NewPortMappingDescription"] = "Router label"
                            readbacks.append(port)
                        elif port == base + 4 and len(readbacks) < 9:
                            readbacks.append(port)
                            trial = len(readbacks)
                            if trial == 2:
                                values["NewEnabled"] = "0"
                            elif trial == 3:
                                values["NewInternalPort"] = str(base + 3)
                            elif trial == 4:
                                values["NewInternalClient"] = "127.0.0.2"
                            elif trial == 5:
                                values["NewPortMappingDescription"] = "OTHER"
                            elif trial in (6, 7):
                                self.fault(714 if trial == 6 else 401)
                                return
                            elif trial == 8:
                                values["NewLeaseDuration"] = "?"

                    elif name == "AddPortMapping":
                        assert args["NewInternalClient"] == "127.0.0.1"
                        assert args["NewEnabled"] == "1"
                        seconds = int(args["NewLeaseDuration"])
                        writes.append(port)
                        leases.append((port, seconds))
                        events.append(("add", port))
                        if port in fallback and (seconds == 600 or cleanup == "finite-refused"):
                            self.fault(725)
                            return
                        assert seconds == (3600 if port in fallback else 600)
                        if cleanup == "lease":
                            now = 0 if writes.count(port) == 1 else 300
                            expires[port] = now + int(args["NewLeaseDuration"])
                        if port == occupied:
                            self.fault(718)
                            return
                        expected = {base + 1: base + 1, base + 3: base + 1, base + 4: base + 2}
                        if pc3:
                            expected = {p: 28772 + p % 2 for p in (28776, 28777, 28778, 28779, 28782)}
                        if replacement or cleanup:
                            expected = {game: game, control: control}
                        if pc3 and 29000 <= port < 29080:
                            expected = {port: 28772}
                        # The attempt at the next base may also meet the existing reservation on its first port.
                        assert int(args["NewInternalPort"]) == expected[port]
                        entries[port] = {key: args[key] for key in ("NewInternalPort", "NewInternalClient",
                                                                    "NewEnabled", "NewPortMappingDescription", "NewLeaseDuration")}
                        if cleanup:
                            if cleanup in ("rewrite", "lost-rewrite"):
                                entries[port]["NewPortMappingDescription"] = "Router " + str(port)
                            if cleanup == "blank" or (cleanup == "interrupted" and port == control):
                                entries[port]["NewPortMappingDescription"] = ""
                            if cleanup == "refused" and port == control:
                                entries[port].update(NewPortMappingDescription="Manual", NewLeaseDuration="0")
                                self.fault(501)
                                return
                            if cleanup.startswith("lost-") and port == lost:
                                if cleanup == "lost-missing":
                                    del entries[port]
                                if cleanup == "lost-other":
                                    entries[port]["NewInternalPort"] = "29103"
                                # Fail after applying the write, before sending any HTTP response.
                                self.close_connection = True
                                return
                        if pc3 and 29000 <= port < 29080 and (port - 29000) % 5 == 0:
                            for slot in (3, 4):
                                entries[port + slot] = row(entries[port], (port - 29000) // 5)
                        if pc3 and port == 28782:
                            entries[port]["NewInternalClient"] = "127.0.0.2"
                    elif name == "DeletePortMapping":
                        assert port in entries and port != occupied
                        if cleanup:
                            assert events[-1] == ("read", port)
                            assert entries[port]["NewLeaseDuration"] != "0"
                        deletes.append(port)
                        events.append(("delete", port))
                        if cleanup == "stuck" and port == control and deletes.count(port) <= 3:
                            pass  # Three acknowledgements with the forward still in place.
                        else:
                            del entries[port]
                    else:
                        raise AssertionError(name)
                xml = "".join(f"<{k}>{v}</{k}>" for k, v in values.items())
                data = envelope(f'<u:{name}Response xmlns:u="{SERVICE}">{xml}</u:{name}Response>')
                self.respond(200, data)
            except Exception as exc:
                errors.append(repr(exc))
                self.fault(501)

    with ThreadingHTTPServer(("127.0.0.1", 0), IGD) as http, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as ssdp:
        ssdp.bind(("127.0.0.1", 0))
        ssdp.settimeout(10)
        url = f"http://127.0.0.1:{http.server_port}/igd.xml"

        def discover():
            try:
                data, peer = ssdp.recvfrom(2048)
                assert peer[0] == "127.0.0.1" and data.startswith(b"M-SEARCH * HTTP/1.1\r\n")
                assert b"urn:schemas-upnp-org:device:InternetGatewayDevice:1" in data
                calls.append("SSDP")
                ssdp.sendto(f"HTTP/1.1 200 OK\r\nLOCATION: {url}\r\n\r\n".encode(), peer)
            except Exception as exc:
                errors.append(repr(exc))

        server = threading.Thread(target=http.serve_forever, args=(0.01,), daemon=True)
        discovery = threading.Thread(target=discover, daemon=True)
        server.start()
        discovery.start()
        try:
            mode = replacement or ("internet-igd-pc3" if pc3 else "internet-igd-loopback")
            if cleanup:
                mode = "cleanup-" + cleanup
            subprocess.run([exe, mode, str(ssdp.getsockname()[1])], check=True, timeout=20)
        finally:
            http.shutdown()
            server.join(3)
            discovery.join(11)
    assert not errors, errors
    if cleanup == "stop-address":
        assert calls == ["SSDP", "description", "GetExternalIPAddress"] and not entries
        return
    if cleanup == "finite-refused":
        assert leases == [(game, 600), (game, 3600)] and not entries and not deletes
        return
    if cleanup == "stall":
        assert readbacks == [game, control, control] and not deletes and set(entries) == {game, control}
        return
    if cleanup == "lease":
        assert writes == [game, control] * 2 and not deletes and expires == {game: 900, control: 900}
        assert all(899 < expires[p] <= 900 for p in entries) and set(entries) == {game, control}
        return
    if cleanup in ("fallback", "mixed"):
        expected = [(game, 600)] + ([(game, 3600)] if game in fallback else []) + [(control, 600), (control, 3600)]
        assert leases == expected * 2 and deletes == [control, game] and not entries
        return
    if cleanup:
        kept = set()
        if cleanup in ("cancel", "renew", "refused", "first-exit", "first-renew", "omitted", "interrupted"):
            kept.add(control)
        if cleanup in ("rewrite", "blank", "lost-rewrite"):
            kept = {game, control}
        assert set(entries) == kept and not kept.intersection(deletes), (cleanup, sorted(entries), deletes)
        if cleanup in ("first-exit", "first-renew", "omitted", "interrupted", "cancel", "renew"):
            manual = entries[control]
            assert manual["NewPortMappingDescription"] == "Manual"
            assert manual["NewLeaseDuration"] == ("3600" if cleanup in ("first-exit", "first-renew", "omitted") else "0")
        assert writes == [game] + ([] if cleanup == "lost-game" else [control]) + ([game] if cleanup in ("renew", "first-renew") else [])
        assert deletes.count(game) == int(game not in kept)
        assert deletes.count(control) == (4 if cleanup == "stuck" else int(control not in kept and cleanup not in ("lost-game", "lost-missing")))
        if cleanup.startswith("lost-"):
            after = events[events.index(("add", lost)) + 1:]
            assert next(event for event in after if event[1] == lost) == ("read", lost)
        for idx, (action, port) in enumerate(events):
            if action == "delete":
                assert events[idx + 1] == ("read", port)
        print("Router cleanup", cleanup, "writes", writes, "deletes", deletes, "remaining", sorted(entries))
        return
    if replacement:
        if replacement == "restored":
            # Same nonce and client again. The original owner check permits both operations.
            assert not entries and writes == [game, control] * 2 and deletes == [control, game]
        else:
            assert set(entries) == {game} and entries[game]["NewLeaseDuration"] == "0"
            assert writes == [game, control] and deletes == [control]
        return
    if pc3:
        assert {p for p in entries if p < 29000} == set(range(28776, 28783))
        assert [p for p in writes if p < 29000] == [28776, 28777, 28778, 28779, 28782]
        assert [readbacks.count(p) for p in range(28776, 28780)] == [4, 4, 3, 3]
        print("PASS r804 six PC3 readbacks usable, no renewal or deletion with a rewritten label")
        expected = []
        for score in range(16):
            p = 29000 + 5 * score
            renew = (score & 11) == 11  # Client, internal port and session label.
            assert readbacks.count(p) == 1
            assert [writes.count(p + i) for i in range(5)] == [1, 1 + renew, 1, int(renew), 0], score
            expected.append(p)
            if (score & 9) == 9:  # Client and session label.
                expected.extend(range(p + 1, p + 5))
        assert deletes == expected, deletes
        print("PASS r804 all 16 field combinations for routing, renewal and removal")
        return
    assert not entries and calls[:3] == ["SSDP", "description", "GetExternalIPAddress"]
    assert calls.count("AddPortMapping") == 5 and deletes == [base + 1, base + 4, base + 3], calls
    assert len(readbacks) == 9 and calls.count("GetGenericPortMappingEntry") == 3
    print("PASS r741 both readbacks, wrong client, port, rewritten description, disabled, missing, generic fallback and unknown lease")
    print("PASS r270 loopback SSDP discovery, IGD SOAP mapping conflict, external address and owned deletion")


if __name__ == "__main__":
    run(sys.argv[1])
    run(sys.argv[1], pc3=True)
    for case in ("manual", "cancel", "restored"):
        run(sys.argv[1], replacement=case)
    print("PASS r804 missing entry, manual replacement and exact session label recovery")
    for case in ("rewrite", "blank", "one-blank", "cancel", "renew", "stuck", "refused", "interrupted",
                 "first-exit", "first-renew", "omitted"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 exact label checks, truncated first read, manual replacements, verified deletion retries")
    for case in ("exit", "immediate", "exit-fault", "stall", "stop-address"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 bounded hosted exit during cleanup and setup, normal deletion and transient fault")
    for case in ("finite-refused", "lease", "fallback", "mixed"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 600-second HOST lease, 725 fallback, mixed renewals and natural expiry")
    for case in ("lost-game", "lost-control", "lost-rewrite", "lost-retry", "lost-missing", "lost-other"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 lost Add response on either listener, exact-label rollback and retry")
    for case in ("slow-address", "cdata", "lf", "header", "close", "close-header"):
        run(sys.argv[1], cleanup=case)
    print("PASS r804 public invite at 1650 ms, indented CDATA, LF headers, empty SOAP header and orderly close")
