/*
 * sim.h —— 电脑仿真辅助接口
 */
#ifndef SIM_H
#define SIM_H

void   SimStart(const char *tracePath);
double SimSeconds(void);
void   SimPressKey(void);
void   SimDumpOled(const char *path, int online);
double SimTrueTemp(double t);
double SimTrueHum(double t);
double SimTrueLight(double t);

#endif /* SIM_H */
