import os
import time
import matplotlib.pyplot as plt
import pandas as pd
from matplotlib.animation import FuncAnimation

# พาธไปยังไฟล์ CSV ของคุณ
CSV_FILE = "sensor_log.csv"


def animate(i):
    if not os.path.exists(CSV_FILE):
        print(f"กำลังรอไฟล์ {CSV_FILE}...")
        return

    try:
        # อ่านไฟล์ CSV
        df = pd.read_csv(CSV_FILE)

        if df.empty:
            return

        # เคลียร์กราฟเก่าเพื่อวาดใหม่
        plt.cla()

        # สมมติว่า CSV ไม่มี Header (หัวคอลัมน์)
        # คอลัมน์ 0 = เวลา/ลำดับ, คอลัมน์ 1 = ค่าจากเซนเซอร์ (เช่น ข้อมูลจาก ESP32)
        # ตัวอย่างการ Plot: ใช้ x เป็นแถวแรก, y เป็นแถวที่สอง
        x = df.iloc[:, 0]
        y = df.iloc[:, 1]

        # วาดกราฟ
        plt.plot(x, y, label="Sensor Data", color="blue", linewidth=1.5)

        # ตกแต่งกราฟ
        plt.title("Real-time ESP32 Sensor Log (Every 10s)", fontsize=14)
        plt.xlabel("Time / Index", fontsize=12)
        plt.ylabel("Value", fontsize=12)
        plt.legend(loc="upper left")
        plt.grid(True, linestyle="--", alpha=0.6)
        plt.tight_layout()

    except Exception as e:
        # ป้องกันสคริปต์พังเวลาที่ไฟล์กำลังถูกเขียนพร้อมกับตอนที่โปรแกรมกำลังอ่าน
        print(f"Error reading file: {e}")


# ตั้งค่าการอัปเดตกราฟอัตโนมัติ
# interval=2000 หมายถึงให้วิ่งมาอ่านไฟล์ใหม่ทุกๆ 2000 มิลลิวินาที (2 วินาที)
ani = FuncAnimation(plt.gcf(), animate, interval=2000, cache_frame_data=False)

plt.show()
