-- A contract stays a contract, although the law has the same type hash.
INSERT INTO item(key,word,type,value) VALUES
 ('k1','contract','Path Bool true true','refl'),('k2','law','Path Bool true true','refl');
INSERT INTO file VALUES(1,'k','k2');
INSERT INTO step VALUES('base','k','k1');
INSERT INTO verdict VALUES('CONTRACT_CHANGED','1:1','','');
