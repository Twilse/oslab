#include "philosopher.h"

// TODO: define some sem if you need
int chopsticks[PHI_NUM];

void init() {
  // init some sem if you need
//  TODO();
  for(int i = 0; i < PHI_NUM; i++){
    chopsticks[i] = sem_open(1);
  }
}

void philosopher(int id) {
  // implement philosopher, remember to call `eat` and `think`
  while (1) {
//    TODO();
    if(id % 2 == 0){
      P(chopsticks[id]);
      P(chopsticks[(id + 1) % PHI_NUM]);
    }else{
      P(chopsticks[(id + 1) % PHI_NUM]);
      P(chopsticks[id]);
    }
    eat(id);
    V(chopsticks[id]);
    V(chopsticks[(id + 1) % PHI_NUM]);
    think(id);
  }
}
