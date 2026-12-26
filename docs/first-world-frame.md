# The frame where the world first appears

The loading screen ends in one frame that draws the world for the first time, and nearly every
texture in it is new to the renderer: about 775 of them, 55 MB. On an M4 Pro at 30 fps and 720p
that frame stayed on screen for 67 ms, two slots of 33, in every run.

## It was not the decoding

The frame trace books 43 ms to decoding, and the first guess was that decoding was the cost. That
column adds up the time of all the worker threads. The renderer thread itself was about 7 ms late.
A Metal System Trace of the frame (`xctrace record --template 'Metal System Trace'`) showed the rest:

| from the start of the upload | a barrier pair per texture | one pair for the batch |
|---|---|---|
| Metal copy encoders | 706 | 2 |
| encoding the copies | 12.1 ms | 4.2 ms |
| first copy starts on the GPU | 11.1 ms | 4.2 ms |
| GPU done with the frame | 34.3 ms | 18.8 ms |

`FlushTextureUploads` recorded barrier, copy, barrier for each texture. MoltenVK ends its copy
encoder at every barrier, so each texture got an encoder of its own, and each one costs encoding, a
pass through the driver (11 ms for that command buffer) and a start and stop on the GPU.

## The change

One `vkCmdPipelineBarrier` with all the images, then all the copies, then one barrier. Nothing about
the copies themselves differs. A texture that is in the batch twice starts a new group, so its two
copies stay in order. `CZ_VK_TEX_BARRIER_EACH=1` is the control: a pair per texture.

Three alternated pairs, same binary (2026-12-26, M4 Pro, 30 fps, 720p):

| | on screen | the title's own frame |
|---|---|---|
| a pair per texture | 67, 67, 67 ms | 50, 50, 50 ms |
| one pair for the batch | 50, 50, 50 ms | 33, 33, 33 ms |

Synchronization validation reported no hazard with 778 textures through the new path. The first
pictures of the world match the control's, but for the zombies, which stand elsewhere in every run.
Not measured on Windows or Linux: a driver that does not split its work at a barrier gains less.

**What transfers:** batch the barriers as well as the submits. The upload path had been batched into
one submit months before, and the cost had moved into the command buffer, where no CPU timer of
ours could see it.
