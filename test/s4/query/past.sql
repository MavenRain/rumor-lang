-- far had the hash of one before, so time order is not hash order. The last
-- history row of free is not its current hash.
INSERT INTO history(seq,id,hash) SELECT 0,b.id,a.hash FROM names a,names b WHERE a.name='one' AND b.name='far';
INSERT INTO history(id,hash) SELECT b.id,a.hash FROM names a,names b WHERE a.name='one' AND b.name='free';
