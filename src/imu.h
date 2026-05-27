#ifndef IMU_H_
#define IMU_H_

int imu_init(void);
int imu_read_accel(double *x, double *y, double *z);

#endif /* IMU_H_ */
