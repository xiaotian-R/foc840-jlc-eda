"""Compare B4's N32Cube assignments with both boards, without EDA or a target."""
import json
from pathlib import Path
import re
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
B4 = ROOT / "firmware/B4"

# The same N32H473CEU7 UQFN48 physical pin numbers are used on U301 and U700.
# Physical number, B4 net, N32Cube signal or GPIO mode.
ASSIGNMENTS = {
    "PC13": (2, "ENC_Z_3V3", "PC13.EXTI13"),
    "PH0": (5, "HSE_IN", "Clock.OSCIN"),
    "PH1": (6, "HSE_OUT", "Clock.OSCOUT"),
    "PA0": (8, "IU_ADC", "ADC1.IN3"),
    "PA1": (9, "IV_ADC", "ADC1.IN4"),
    "PA2": (10, "USART_TX", "USART2.TX"),
    "PA3": (11, "USART_RX", "USART2.RX"),
    "PA4": (12, "VBUS_ADC", "ADC2.IN17"),
    "PA5": (13, "NTC_ADC", "ADC2.IN13"),
    "PA6": (14, "HALL_U_3V3", "PA6.Input"),
    "PA7": (15, "HALL_V_3V3", "PA7.Input"),
    "PC4": (16, "RUN_EN", "PC4.Output"),
    "PB0": (17, "HALL_W_3V3", "PB0.Input"),
    "PB1": (18, "IW_ADC", "ADC1.IN12"),
    "PB2": (19, "V5_MON_ADC", "ADC2.IN12"),
    "PB10": (22, "ENCPWR_EN", "PB10.Output"),
    "PB11": (24, "ENCPWR_FAULT", "PB11.Input"),
    "PB12": (25, "FAULT_BKIN", "ATIM1.BKIN"),
    "PB13": (26, "PWM_UL", "ATIM1.CH1N"),
    "PB14": (27, "PWM_VL", "ATIM1.CH2N"),
    "PB15": (28, "PWM_WL", "ATIM1.CH3N"),
    "PC6": (29, "FAULT_CLR", "PC6.Output"),
    "PA8": (30, "PWM_UH", "ATIM1.CH1"),
    "PA9": (31, "PWM_VH", "ATIM1.CH2"),
    "PA10": (32, "PWM_WH", "ATIM1.CH3"),
    "PA11": (33, "ENC_A_3V3", "GTIM3.CH1"),
    "PA12": (34, "ENC_B_3V3", "GTIM3.CH2"),
    "PA13": (36, "SWDIO", "SYS.SWDIO"),
    "PA14": (37, "SWCLK", "SYS.SWCLK"),
    "PB6": (44, "RUN_LED", "PB6.Output"),
    "PB7": (45, "FAULT_MON", "PB7.Input"),
    "PB8": (46, "BOOT0", "PB8.BOOT0"),
}


def b4_pads():
    with ZipFile(B4 / "hardware/FOC_N32H473_PCB_B4.zip") as z:
        if z.testzip() is not None:
            raise ValueError("B4 ZIP CRC mismatch")
        data = z.read("FOC_N32H473_PCB_B4/pcb/PCB1.epcb2").decode("utf-8")
    pads, ids = {}, set()
    for line in data.splitlines():
        if not line.startswith(('{"type":"ATTR"', '{"type":"PAD_NET"')):
            continue
        head, desc = line.split("||", 1)
        hdr, item = json.loads(head), json.loads(desc.rstrip("|"))
        if hdr["type"] == "ATTR":
            if item.get("key") == "Designator" and item.get("value") == "U301":
                ids.add(item["parentId"])
        else:
            _, uid, pad, _ = json.loads(hdr["id"])
            pads[uid, pad] = item["padNet"]
    (uid,) = ids
    return {n: pads[uid, str(n)] for n in range(1, 50)}


def main():
    with ZipFile(B4 / "PMSM_FOC.ntfx") as z:
        if z.testzip() or json.loads(z.read("LastLoadProject.dat"))["mcuName_packg"] != "N32H473CEU7_UQFN48":
            raise ValueError("Check the N32Cube project and MCU package")
        pins = json.loads(z.read("PinStates.dat"))["list"]
        config = {p["Key"]: p["Value"]["fuctionOnPin"] for p in pins}
    if len(pins) != len(ASSIGNMENTS) or config.keys() != ASSIGNMENTS.keys():
        raise ValueError("B4 pin set changed")
    latest = json.loads((ROOT / "verification/frozen-pins.json").read_text(encoding="utf-8"))
    nets = {int(p["pin"]): p["net"] for p in latest["pins"] if p["ref"] == "U700"}
    table = (ROOT / "docs/design/mcu-pins.md").read_text(encoding="utf-8")
    doc = {int(n): (name, net) for n, name, net in re.findall(
        r"^\| (\d+) \| (P[A-Z]\d+)[^|]*\| `([^`]+)` \|", table, re.M)}
    pads = b4_pads()
    print("Pin  GPIO   B4 U301           B4 N32Cube      FOC840 U700")
    for gpio, (n, net, fn) in ASSIGNMENTS.items():
        if pads[n] != net or config[gpio] != fn or doc[n] != (gpio, nets[n]):
            raise ValueError(f"Review {gpio}: {pads[n]}, {config[gpio]}, {doc[n]}, {nets[n]}")
        print(f"{n:3}  {gpio:6} {net:17} {fn:15} {nets[n]}")
    print(f"Verified {len(pins)} B4 assignments. FOC840 v0.1.0 needs a separate firmware port.")


if __name__ == "__main__":
    main()
