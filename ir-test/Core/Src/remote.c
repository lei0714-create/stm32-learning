/* [改动-红外遥控实验] 红外NEC解码驱动, 基于正点实验28移植到CubeMX */
#include "remote.h"
#include "tim.h"

/* 解码状态字 g_remote_sta:
 * bit7   已收到引导码
 * bit6   已收到一帧完整数据(主循环据此取键值)
 * bit5   保留
 * bit4   下降沿已捕获(一次电平对)标志
 * bit3:0 更新中断(10ms)溢出计数
 */
uint8_t  g_remote_sta = 0;
uint32_t g_remote_data = 0;   /* 收到的32位数据 */
uint8_t  g_remote_cnt = 0;    /* 重复码/按键次数 */

/**
 * @brief 启动红外输入捕获
 * @note  TIM4时基/通道/滤波/NVIC已由CubeMX(MX_TIM4_Init)配置好,
 *        这里只需开启通道捕获中断并使能更新中断
 */
void remote_init(void)
{
    HAL_TIM_IC_Start_IT(&htim4, REMOTE_TIMX_CH);      /* 开启CH4捕获中断 */
    __HAL_TIM_ENABLE_IT(&htim4, TIM_IT_UPDATE);      /* 使能更新(溢出)中断 */
}

/**
 * @brief 更新中断回调: TIM4每10ms溢出一次
 *        用于判断一帧数据是否结束、以及重复码间隔
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == REMOTE_TIMX)
    {
        if (g_remote_sta & 0x80)             /* 已收到引导码 */
        {
            g_remote_sta &= ~0x10;           /* 清下降沿标志 */

            if ((g_remote_sta & 0x0F) == 0x00)
            {
                g_remote_sta |= 1 << 6;      /* 溢出计数归零, 标记一帧数据采集完成 */
            }

            if ((g_remote_sta & 0x0F) < 14)
            {
                g_remote_sta++;              /* 累计溢出次数 */
            }
            else
            {
                g_remote_sta &= ~(1 << 7);   /* 超时, 清引导码标志 */
                g_remote_sta &= 0xF0;        /* 清溢出计数 */
            }
        }
    }
}

/**
 * @brief 输入捕获回调: 测高电平脉宽并按NEC解码
 *
 * NEC帧: 引导码(9ms低+4.5ms高) + 地址8 + 地址反8 + 命令8 + 命令反8 (低位先发)
 * 位定义(高电平宽度): 0=0.56ms, 1=1.68ms; 重复码高电平2.25ms
 */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == REMOTE_TIMX)
    {
        uint16_t dval;                       /* 本次高电平持续时间(us) */

        if (RDATA)                           /* 引脚为高: 刚抓到上升沿 */
        {
            __HAL_TIM_SET_CAPTUREPOLARITY(&htim4, REMOTE_TIMX_CH, TIM_INPUTCHANNELPOLARITY_FALLING); /* 改下降沿 */
            __HAL_TIM_SET_COUNTER(&htim4, 0);/* 计数器清零, 重新计时 */
            g_remote_sta |= 0x10;            /* 标记上升沿已来 */
        }
        else                                 /* 引脚为低: 刚抓到下降沿, CCR即高电平时长 */
        {
            dval = HAL_TIM_ReadCapturedValue(&htim4, REMOTE_TIMX_CH);
            __HAL_TIM_SET_CAPTUREPOLARITY(&htim4, REMOTE_TIMX_CH, TIM_INPUTCHANNELPOLARITY_RISING);  /* 改回上升沿 */

            if (g_remote_sta & 0x10)
            {
                if (g_remote_sta & 0x80)     /* 已收到引导码, 正在收数据位 */
                {
                    if (dval > 300 && dval < 800)        /* 560us: 逻辑0 */
                    {
                        g_remote_data >>= 1;
                        g_remote_data &= ~0x80000000;    /* 最高位补0 */
                    }
                    else if (dval > 1400 && dval < 1800) /* 1680us: 逻辑1 */
                    {
                        g_remote_data >>= 1;
                        g_remote_data |= 0x80000000;     /* 最高位补1 */
                    }
                    else if (dval > 2000 && dval < 3000) /* 2250us: 重复码 */
                    {
                        g_remote_cnt++;
                        g_remote_sta &= 0xF0;
                    }
                }
                else if (dval > 4200 && dval < 4700)     /* 4500us: 引导码 */
                {
                    g_remote_sta |= 1 << 7;              /* 标记收到引导码 */
                    g_remote_cnt = 0;
                }
            }

            g_remote_sta &= ~(1 << 4);
        }
    }
}

/**
 * @brief 轮询解码(主循环调用)
 * @return 0=无有效按键; 非0=命令码(键值)
 *
 * 32位数据布局(低位先发, 右移补高位):
 *   [7:0]=地址, [15:8]=地址反码, [23:16]=命令, [31:24]=命令反码
 */
uint8_t remote_scan(void)
{
    uint8_t sta = 0;
    uint8_t t1, t2;

    if (g_remote_sta & (1 << 6))
    {
        t1 = g_remote_data;                 /* 地址码 */
        t2 = (g_remote_data >> 8) & 0xff;   /* 地址反码 */

        if ((t1 == (uint8_t)~t2) && t1 == REMOTE_ID)
        {
            t1 = (g_remote_data >> 16) & 0xff;  /* 命令码 */
            t2 = (g_remote_data >> 24) & 0xff;  /* 命令反码 */

            if (t1 == (uint8_t)~t2)
            {
                sta = t1;                   /* 校验通过, 返回键值 */
            }
        }

        if ((sta == 0) || ((g_remote_sta & 0x80) == 0))
        {
            g_remote_sta &= ~(1 << 6);      /* 清"帧完成"标志 */
            g_remote_cnt = 0;
        }
    }

    return sta;
}