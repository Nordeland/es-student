import serial
from serial.tools import list_ports
import time
import csv
import argparse
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def find_board():
    for port in list_ports.comports():
        if port.vid == 0x2E8A and port.pid == 0x000A:
            return port
    return None


def load_csv(csv_name):
    times, voltages, temps = [], [], []
    with open(csv_name, "r", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            times.append(float(row["time_s"]))
            voltages.append(float(row["voltage_v"]))
            temps.append(float(row["temp_c"]))
    return times, voltages, temps


def plot(csv_name, png_name):
    times, voltages, temps = load_csv(csv_name)
    fig, (top, bottom) = plt.subplots(2, 1, sharex=True, figsize=(8, 6))
    
    top.plot(times, voltages)
    top.set_ylabel("Напряжение на GP26, В")
    top.grid(True)
    
    bottom.plot(times, temps, color="tab:red")
    bottom.set_ylabel("Температура кристалла, °C")
    bottom.set_xlabel("Время, с")
    bottom.grid(True)
    
    fig.tight_layout()
    fig.savefig(png_name)
    print("График сохранён в " + png_name)


def main():
    parser = argparse.ArgumentParser(description="Сбор телеметрии прибора 311-adc")
    parser.add_argument("--seconds", type=float, default=10, help="сколько секунд принимать поток")
    parser.add_argument("--period", type=int, default=100, help="период телеметрии, мс")
    parser.add_argument("--plot", metavar="CSV", help="только построить график из готового файла")
    args = parser.parse_args()

    
    if args.plot:
        plot(args.plot, "telemetry.png")
        return

   
    board = find_board()
    if board is None:
        print("Плата не найдена. Проверьте кабель и прошивку.")
        return

    print(f"Плата на порту {board.device}, принимаю телеметрию")

    records = []
    start_time_us = None

    with serial.Serial(board.device, timeout=1) as port:
        time.sleep(0.5)
        port.reset_input_buffer()
        
      
        port.write(f"tm_start {args.period}\n".encode("ascii"))
        
        start_time = time.time()
        
       
        while time.time() - start_time < args.seconds:
            line = port.readline().decode("ascii", "replace").strip()
            if line.startswith("tm: "):
                parts = line.split()
                if len(parts) == 4:
                    time_us = int(parts[1])
                    voltage = float(parts[2])
                    temp = float(parts[3])
                    
                    if start_time_us is None:
                        start_time_us = time_us
                    
                    time_s = (time_us - start_time_us) / 1_000_000.0
                    records.append((time_s, voltage, temp))
                    
                    if len(records) % 10 == 0:
                        print(f"{time_s:7.3f} с  {voltage:.3f} В  {temp:.1f} °C")
                        
    
        port.write(b"tm_stop\n")

  
    csv_name = "telemetry.csv"
    with open(csv_name, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["time_s", "voltage_v", "temp_c"])
        for row in records:
            writer.writerow(row)
            
    print(f"Записей {len(records)}, сохранены в {csv_name}")
    
  
    plot(csv_name, "telemetry.png")


if __name__ == "__main__":
    main()