"""Read the public domestic mall detail page for an identified component."""
import argparse
import json
import re
import urllib.request
from datetime import datetime, timezone, timedelta
from urllib.parse import urlsplit


def read_stock(url, code, mpn):
    parsed = urlsplit(url)
    if parsed.scheme != "https" or parsed.netloc != "item.szlcsc.com":
        raise ValueError("Use a domestic item.szlcsc.com HTTPS product or datasheet URL")
    match = re.search(r"/(\d+)\.html$", parsed.path)
    if not match:
        raise ValueError("Use the actual product URL, including its numeric product ID.")
    product_id = match.group(1)
    product_url = f"https://item.szlcsc.com/{product_id}.html"
    req = urllib.request.Request(product_url, headers={"Cache-Control": "no-cache"})
    with urllib.request.urlopen(req, timeout=25) as response:
        page = response.read()
    script = re.search(rb'<script[^>]*id="__NEXT_DATA__"[^>]*>(.*?)</script>', page, re.S)
    if not script:
        raise ValueError("Public product data is unavailable; quantity is unknown.")
    props = json.loads(script[1])["props"]["pageProps"]
    data = props["webData"]
    item = data["productRecord"]
    if (item["productCode"], item["productModel"], str(item["productId"])) != (code, mpn, product_id):
        raise ValueError("The detail page does not match the requested component.")
    count = data.get("totalStockNumber")
    if type(count) is not int or count < 0:
        raise ValueError("Domestic stock quantity is unavailable.")
    return {"code": code, "mpn": mpn, "domesticQuantity": count, "unit": item.get("productUnit"),
            "gd": data.get("gdWarehouseStockNumber"), "js": data.get("jsWarehouseStockNumber"),
            "source": product_url, "pageGeneratedAt": props.get("pageGeneratedAt"),
            "queriedAt": datetime.now(timezone(timedelta(hours=8))).isoformat(timespec="seconds")}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("url", "code", "mpn"):
        parser.add_argument(name)
    a = parser.parse_args()
    print(json.dumps(read_stock(a.url, a.code, a.mpn), ensure_ascii=False, indent=2))

