"""静态服务，支持 HTTP Range，浏览器才能拖动进度。"""
import os
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer


class LimitedFile:
    def __init__(self, file, remaining):
        self.file = file
        self.remaining = remaining

    def read(self, size=-1):
        if self.remaining <= 0:
            return b""
        if size < 0 or size > self.remaining:
            size = self.remaining
        data = self.file.read(size)
        self.remaining -= len(data)
        return data

    def close(self):
        self.file.close()


class RangeHandler(SimpleHTTPRequestHandler):
    def send_head(self):
        path = self.translate_path(self.path)
        if os.path.isdir(path):
            return super().send_head()
        try:
            file = open(path, "rb")
        except OSError:
            self.send_error(404)
            return None
        size = os.fstat(file.fileno()).st_size
        content_type = self.guess_type(path)
        range_header = self.headers.get("Range")
        if not range_header:
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Accept-Ranges", "bytes")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("Content-Length", str(size))
            self.end_headers()
            return file
        try:
            unit, spec = range_header.split("=", 1)
            if unit.strip() != "bytes":
                raise ValueError
            start_text, end_text = spec.split("-", 1)
            if start_text == "":
                suffix = int(end_text)
                start = max(0, size - suffix)
                end = size - 1
            else:
                start = int(start_text)
                end = int(end_text) if end_text else size - 1
        except ValueError:
            file.close()
            self.send_error(400, "Invalid Range")
            return None
        if start >= size or start < 0 or end < start:
            file.close()
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{size}")
            self.end_headers()
            return None
        end = min(end, size - 1)
        length = end - start + 1
        self.send_response(206)
        self.send_header("Content-Type", content_type)
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.send_header("Content-Length", str(length))
        self.end_headers()
        file.seek(start)
        return LimitedFile(file, length)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    os.chdir(root)
    port = 8765
    server = ThreadingHTTPServer(("127.0.0.1", port), RangeHandler)
    print(f"http://127.0.0.1:{port}/web/", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
