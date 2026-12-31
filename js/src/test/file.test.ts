import { promises as fs } from 'fs'
import { join } from 'path'

import { createLazPerf } from '..'
import { parseHeader } from './utils'

const testdatadir = join(__dirname, '../../../cpp/test/raw-sets')

test('file reader', async () => {
  const file = await fs.readFile(join(testdatadir, 'autzen_trim.laz'))

  const {
    pointDataRecordFormat,
    pointDataRecordLength,
    pointCount,
    scale,
    offset,
    min,
    max,
  } = parseHeader(file)

  // Check some header values for sanity, for example we want to make sure we
  // don't get a pointCount of 0 and then not perform any data checks.
  expect(pointDataRecordFormat).toEqual(3)
  expect(pointDataRecordLength).toEqual(34)
  expect(pointCount).toEqual(110_000)
  expect(scale).toEqual([0.01, 0.01, 0.01])
  expect(min.every((v, i) => v < max[i])).toBe(true)

  // Create our Emscripten module.
  const LazPerf = await createLazPerf()
  const laszip = new LazPerf.LASZip()

  // Allocate our memory in the Emscripten heap: a filePtr buffer for our
  // compressed content and a single point's worth of bytes for our output.
  const dataPtr = LazPerf._malloc(pointDataRecordLength)
  const filePtr = LazPerf._malloc(file.byteLength)

  // Copy our data into the Emscripten heap so we can point at it in getPoint().
  LazPerf.HEAPU8.set(
    new Uint8Array(file.buffer, file.byteOffset, file.byteLength),
    filePtr
  )

  try {
    laszip.open(filePtr, file.byteLength)

    for (let i = 0; i < pointCount; ++i) {
      laszip.getPoint(dataPtr)

      // Now our dataPtr (in the Emscripten heap) contains our point data, copy
      // it out into our own Buffer.
      const pointbuffer = Buffer.from(
        LazPerf.HEAPU8.buffer,
        dataPtr,
        pointDataRecordLength
      )

      // Grab the scaled/offset XYZ values and reverse the scale/offset to get
      // their absolute positions.  It would be possible to add checks for
      // attributes other than XYZ here - our pointbuffer contains an entire
      // point whose format corresponds to the pointDataRecordFormat above.
      const point = [
        pointbuffer.readInt32LE(0),
        pointbuffer.readInt32LE(4),
        pointbuffer.readInt32LE(8),
      ].map((v, i) => v * scale[i] + offset[i])

      // Doing 6 expect(point[n]).toBeGreaterThanOrEqual(min[n]) style checks in
      // this tight loop slows down the test by 50x, so do a quicker check.
      if (point.some((v, i) => v < min[i] || v > max[i])) {
        console.error(i, point, min, max)
        throw new Error(`Point ${i} out of expected range`)
      }
    }
  } finally {
    LazPerf._free(filePtr)
    LazPerf._free(dataPtr)
    laszip.delete()
  }
})

test('not legacy point count', async () => {
  const file = await fs.readFile(join(testdatadir, 'point-time-1.4.las.laz'))

  // Overwrite the legacy point count with a zero value.  In our
  // laszip.pointCount() below, we should still get the right value from the
  // non-legacy field.
  file.writeUint32LE(0, 107)

  const { pointDataRecordLength } = parseHeader(file)

  const LazPerf = await createLazPerf()
  const laszip = new LazPerf.LASZip()

  // Allocate our memory in the Emscripten heap: a filePtr buffer for our
  // compressed content and a single point's worth of bytes for our output.
  const dataPtr = LazPerf._malloc(pointDataRecordLength)
  const filePtr = LazPerf._malloc(file.byteLength)

  // Copy our data into the Emscripten heap so we can point at it in getPoint().
  LazPerf.HEAPU8.set(
    new Uint8Array(file.buffer, file.byteOffset, file.byteLength),
    filePtr
  )

  try {
    laszip.open(filePtr, file.byteLength)
    expect(laszip.getCount()).toEqual(1065)
  } finally {
    LazPerf._free(filePtr)
    LazPerf._free(dataPtr)
    laszip.delete()
  }
})

test('EVLR length that wraps around a 32-bit pointer', async () => {
  const file = await fs.readFile(join(testdatadir, 'point-time-1.4.las.laz'))

  // Append an EVLR header whose length moves a 32-bit pointer back to the start
  // of the header, and claim that there are 1000 of them.  Without a check, the
  // same header is read 1000 times and the file opens.
  const evlrHeaderSize = 60
  const evlr = Buffer.alloc(evlrHeaderSize)
  evlr.writeBigUInt64LE(BigInt(2 ** 32 - evlrHeaderSize), 20)
  file.writeBigUInt64LE(BigInt(file.byteLength), 235)
  file.writeUInt32LE(1000, 243)
  const data = Buffer.concat([file, evlr])

  const LazPerf = await createLazPerf()
  const laszip = new LazPerf.LASZip()
  const filePtr = LazPerf._malloc(data.byteLength)
  LazPerf.HEAPU8.set(
    new Uint8Array(data.buffer, data.byteOffset, data.byteLength),
    filePtr
  )

  // The exception isn't an Error, and its type depends on the Emscripten version.
  let threw = false
  try {
    laszip.open(filePtr, data.byteLength)
  } catch (e) {
    threw = true
  }
  expect(threw).toBe(true)
})
