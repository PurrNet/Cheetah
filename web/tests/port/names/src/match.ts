/* A game of pairs.
   MIT */

// Its own classes have the package's names.
export class Match {
  found = 0;
}

export function simulate(times: number): number {
  return times * 2;
}

export class Simulated {
	score = 0;
	best = new Match();

	update(dt: number): void {
		this.score += simulate(1) * dt;
	}
}
