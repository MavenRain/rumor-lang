DELETE FROM history WHERE id=(SELECT id FROM names WHERE module='caller');
DELETE FROM names WHERE module='caller';
