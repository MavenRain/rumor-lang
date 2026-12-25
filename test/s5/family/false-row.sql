-- A false law that uses the family never.F. The hashes and the dependency are
-- correct, so only a check of never.F at the size 0 finds the fault.
INSERT INTO definitions(hash,type_hash,text) VALUES
 ('d5fb8d373af0e918c99e4059c655148d4472d2d19510419d3f5422b8c608801b',
  '1d8ecb79c88e829caeebb7122c027864773a0c15ba795e40d58e5ba6738c23ec',
  'law _ : Path (Fin 2) 0 1 := #4caa450627daea5b11e30c32787efee2da1d8dbccab3d6baae9cb380259906db 0'||char(10));
INSERT INTO dependencies(owner,dep) VALUES
 ('d5fb8d373af0e918c99e4059c655148d4472d2d19510419d3f5422b8c608801b',
  '4caa450627daea5b11e30c32787efee2da1d8dbccab3d6baae9cb380259906db');
