#pragma once
#include <QByteArray>
#include <QList>
// Transport-independent stream parser; preserves partial frames between reads.
inline QList<QByteArray> extractFrames(QByteArray& buffer,const QByteArray& bytes){
 buffer+=bytes;QList<QByteArray> frames;
 while(!buffer.isEmpty()){int i=buffer.indexOf(char(0xAB));if(i<0){buffer.clear();break;}if(i>0)buffer.remove(0,i);if(buffer.size()<5)break;if((unsigned char)buffer[4]!=0xCD){buffer.remove(0,1);continue;}frames.append(buffer.first(5));buffer.remove(0,5);}return frames;
}
