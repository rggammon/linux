import base64
import hashlib
import re
import socket
import urllib.request

CAM_IP = "192.168.50.6"


def secrets():
    sec = {}
    with open(r"C:\geoduck\secrets.local", encoding="utf-8") as f:
        for line in f:
            m = re.match(r"\s*([A-Za-z0-9_]+)\s*=\s*(.*?)\s*$", line)
            if m:
                sec[m.group(1)] = m.group(2).strip("\"'")
    return sec


def web_creds():
    s = secrets()
    return s["TRENDNET_CAM_USER"], s["TRENDNET_CAM_PASSWORD"]


def http_opener():
    user, pw = web_creds()
    base = f"http://{CAM_IP}"
    pm = urllib.request.HTTPPasswordMgrWithDefaultRealm()
    pm.add_password(None, base, user, pw)
    return urllib.request.build_opener(
        urllib.request.HTTPDigestAuthHandler(pm), urllib.request.HTTPBasicAuthHandler(pm)
    )


def _rtsp_request(method, url, cseq, auth=None, extra=""):
    s = socket.create_connection((CAM_IP, 554), timeout=5)
    req = f"{method} {url} RTSP/1.0\r\nCSeq: {cseq}\r\nUser-Agent: probe\r\n{extra}"
    if auth:
        req += f"Authorization: {auth}\r\n"
    s.sendall((req + "\r\n").encode())
    s.settimeout(5)
    data = b""
    try:
        while True:
            d = s.recv(65536)
            if not d:
                break
            data += d
            if b"\r\n\r\n" in data:
                head, _, body = data.partition(b"\r\n\r\n")
                m = re.search(rb"Content-Length:\s*(\d+)", head, re.I)
                if not m or len(body) >= int(m.group(1)):
                    break
    except socket.timeout:
        pass
    s.close()
    return data.decode(errors="replace")


def rtsp_describe(path):
    """DESCRIBE with Basic or Digest auth; returns (status_line, response_text)."""
    user, pw = web_creds()
    url = f"rtsp://{CAM_IP}:554/{path}"
    extra = "Accept: application/sdp\r\n"
    resp = _rtsp_request("DESCRIBE", url, 1, extra=extra)
    if " 401" in resp.split("\r\n", 1)[0]:
        wa = [l for l in resp.split("\r\n") if l.lower().startswith("www-authenticate")]
        dig = next((l for l in wa if "Digest" in l), None)
        if dig:
            realm = re.search(r'realm="([^"]+)"', dig).group(1)
            nonce = re.search(r'nonce="([^"]+)"', dig).group(1)
            ha1 = hashlib.md5(f"{user}:{realm}:{pw}".encode()).hexdigest()
            ha2 = hashlib.md5(f"DESCRIBE:{url}".encode()).hexdigest()
            r = hashlib.md5(f"{ha1}:{nonce}:{ha2}".encode()).hexdigest()
            auth = (f'Digest username="{user}", realm="{realm}", nonce="{nonce}", '
                    f'uri="{url}", response="{r}"')
        else:
            auth = "Basic " + base64.b64encode(f"{user}:{pw}".encode()).decode()
        resp = _rtsp_request("DESCRIBE", url, 2, auth=auth, extra=extra)
    return resp.split("\r\n", 1)[0], resp
