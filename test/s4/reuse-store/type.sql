-- The law gets the type hash of a definition.
UPDATE definitions SET type_hash=(SELECT type_hash FROM definitions WHERE text LIKE 'def %' LIMIT 1) WHERE text LIKE '% true := refl_';
