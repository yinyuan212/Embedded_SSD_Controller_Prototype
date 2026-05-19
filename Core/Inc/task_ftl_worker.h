#ifndef NVME_WORKER_H
#define NVME_WORKER_H

// 給 FreeRTOS 呼叫的 Task B 進入點
void Start_FTL_Worker_Task(void *argument);

#endif /* NVME_WORKER_H */
