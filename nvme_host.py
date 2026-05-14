import serial
import time

# 替換成你的 STM32 COM Port 號碼
COM_PORT = 'COM4' 
BAUD_RATE = 115200


#Host 寫入指令 (Write): W,<CMD_ID>,<LBA>,<DATA>\n
#範例: W,1001,5,HelloWorld\n (將 HelloWorld 寫入 LBA 5)

#Host 讀取指令 (Read): R,<CMD_ID>,<LBA>\n
#範例: R,1002,5\n (讀取 LBA 5 的資料)

#SSD 回報完成 (CQ Response): C,<CMD_ID>,<STATUS>,<DATA>\n
#範例: C,1001,0,\n (寫入成功，Status 0)
#範例: C,1002,0,HelloWorld\n (讀取成功，附帶資料)



def send_command_and_wait(ser, cmd_str):
    print(f"[Host -> SQ] 傳送指令: {cmd_str.strip()}")
    
    # 【關鍵修改】不要一次整坨送，改成一個一個字元送 (模擬人類打字)
    for char in cmd_str:
        ser.write(char.encode('utf-8'))
        time.sleep(0.002) # 每個字元停頓 2 毫秒，讓 STM32 有時間消化中斷
    
    # 等待 SSD 處理並透過 CQ 回報
    timeout = time.time() + 20.0 
    while True:
        if ser.in_waiting > 0:
            response = ser.readline().decode('utf-8').strip()
            print(f"[CQ -> Host] 收到回報: {response}\n")
            break
        if time.time() > timeout:
            print("[Error] 等待 CQ 回應超時！(請確認 STM32 是否當機)\n")
            break

try:
    # 開啟 Serial Port
    with serial.Serial(COM_PORT, BAUD_RATE, timeout=1) as ser:
        print(f"=== 成功連線至虛擬 NVMe SSD ({COM_PORT}) ===\n")
        
        # 等待 STM32 開機初始化完成
        time.sleep(2) 
        ser.reset_input_buffer()

        # 測試情境 1：寫入資料到 LBA 10
        write_cmd = "W,100,10,This_is_Frank_Test_Data\n"
        send_command_and_wait(ser, write_cmd)
        
        time.sleep(0.5) # 模擬 Host 處理其他事情

        # 測試情境 2：讀出 LBA 10 的資料驗證
        read_cmd = "R,101,10\n"
        send_command_and_wait(ser, read_cmd)

except Exception as e:
    print(f"連線錯誤: {e}")