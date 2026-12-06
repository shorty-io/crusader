#ifndef _SCORES_H
#define _SCORES_H

extern char score[20];

void loadScores();
void writeScores();
void showScores();
void showIntAsScore(short px, short py, short intValue);
void sortScore(short entry);

#endif
